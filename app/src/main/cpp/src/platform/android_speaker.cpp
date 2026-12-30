#ifdef __ANDROID__

// The app is compiled for Android 24, where even the types of AAudio's functions cannot be named without this.
#define __ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__

#include "platform/android_speaker.h"

#include <aaudio/AAudio.h>
#include <android/api-level.h>
#include <dlfcn.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <thread>
#include <vector>

#include "base/threads.h"
#include "media/media_library.h"

namespace kortavo::platform {
namespace {

constexpr int kOldest = 27;                              // AAudio came with 26, and loses sound there
constexpr int32_t kAhead = media::kSampleRate * 3 / 10;  // frames
constexpr size_t kBlock = 512;
constexpr int64_t kWriteWait = 50'000'000;               // nanoseconds
constexpr auto kLookAgain = std::chrono::milliseconds(4);
constexpr Micros kFirstSound = 60'000;                   // from the start until something is heard, before the phone tells
constexpr Micros kLongest = kSecond;

// The library is not there on older phones, so its functions are looked up when the program runs.
struct Functions {
    decltype(&AAudio_createStreamBuilder) createBuilder;
    decltype(&AAudioStreamBuilder_setSampleRate) setRate;
    decltype(&AAudioStreamBuilder_setChannelCount) setChannels;
    decltype(&AAudioStreamBuilder_setFormat) setFormat;
    decltype(&AAudioStreamBuilder_setBufferCapacityInFrames) setCapacity;
    decltype(&AAudioStreamBuilder_openStream) openStream;
    decltype(&AAudioStreamBuilder_delete) deleteBuilder;
    decltype(&AAudioStream_close) close;
    decltype(&AAudioStream_requestStart) start;
    decltype(&AAudioStream_requestPause) pause;
    decltype(&AAudioStream_write) write;
    decltype(&AAudioStream_setBufferSizeInFrames) setSize;
    decltype(&AAudioStream_getSampleRate) rateOf;
    decltype(&AAudioStream_getChannelCount) channelsOf;
    decltype(&AAudioStream_getFormat) formatOf;
    decltype(&AAudioStream_getFramesWritten) written;
    decltype(&AAudioStream_getTimestamp) timestamp;
    decltype(&AAudioStream_getXRunCount) gaps;

    static const Functions* get() {
        static Functions all;
        static const bool found = android_get_device_api_level() >= kOldest && all.find();
        return found ? &all : nullptr;
    }

private:
    bool find() {
        void* const library = dlopen("libaaudio.so", RTLD_NOW);
        if (library == nullptr) return false;
        const auto look = [library](const char* name, auto& function) {
            function = reinterpret_cast<std::decay_t<decltype(function)>>(dlsym(library, name));
            return function != nullptr;
        };
        return look("AAudio_createStreamBuilder", createBuilder) && look("AAudioStreamBuilder_setSampleRate", setRate) && look("AAudioStreamBuilder_setChannelCount", setChannels) &&
               look("AAudioStreamBuilder_setFormat", setFormat) && look("AAudioStreamBuilder_setBufferCapacityInFrames", setCapacity) && look("AAudioStreamBuilder_openStream", openStream) &&
               look("AAudioStreamBuilder_delete", deleteBuilder) && look("AAudioStream_close", close) && look("AAudioStream_requestStart", start) && look("AAudioStream_requestPause", pause) &&
               look("AAudioStream_write", write) && look("AAudioStream_setBufferSizeInFrames", setSize) && look("AAudioStream_getSampleRate", rateOf) &&
               look("AAudioStream_getChannelCount", channelsOf) && look("AAudioStream_getFormat", formatOf) && look("AAudioStream_getFramesWritten", written) &&
               look("AAudioStream_getTimestamp", timestamp) && look("AAudioStream_getXRunCount", gaps);
    }
};

struct StreamCloser {
    void operator()(AAudioStream* stream) const {
        // At once, instead of when all is heard that was written; the phone fades it out.
        Functions::get()->pause(stream);
        Functions::get()->close(stream);
    }
};
using StreamHandle = std::unique_ptr<AAudioStream, StreamCloser>;

class DeepSpeaker final : public engine::AudioOutput {
public:
    explicit DeepSpeaker(const Functions& audio) : audio_(audio) {}
    ~DeepSpeaker() override { stop(); }

    bool start(Fill fill) override {
        stop();
        fill_ = std::move(fill);
        gaps_ = 0;
        if (!open()) return false;
        ends_ = false;
        thread_ = std::thread([this] { work(); });
        return true;
    }

    void stop() override {
        ends_ = true;
        if (thread_.joinable()) thread_.join();
        stream_.reset();
    }

    // Asked by `fill`, on the thread that writes.
    Micros latency() const override {
        if (!stream_) return 0;
        const int64_t written = audio_.written(stream_.get());
        int64_t heard = 0, at = 0;
        if (audio_.timestamp(stream_.get(), CLOCK_MONOTONIC, &heard, &at) != AAUDIO_OK || heard <= 0) return media::samplesToTime(written) + kFirstSound;
        timespec now{};
        clock_gettime(CLOCK_MONOTONIC, &now);
        const Micros since = (static_cast<int64_t>(now.tv_sec) * 1'000'000'000 + now.tv_nsec - at) / 1000;
        return std::clamp<Micros>(media::samplesToTime(written - heard) - since, 0, kLongest);
    }

    bool isDeep() const override { return true; }
    int gaps() const override { return gaps_; }

private:
    bool open() {
        stream_.reset();
        AAudioStreamBuilder* builder = nullptr;
        if (audio_.createBuilder(&builder) != AAUDIO_OK || builder == nullptr) return false;
        audio_.setRate(builder, media::kSampleRate);
        audio_.setChannels(builder, media::kChannels);
        audio_.setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
        audio_.setCapacity(builder, kAhead);
        AAudioStream* stream = nullptr;
        const aaudio_result_t opened = audio_.openStream(builder, &stream);
        audio_.deleteBuilder(builder);
        if (opened != AAUDIO_OK || stream == nullptr) return false;
        stream_.reset(stream);
        if (audio_.rateOf(stream) != media::kSampleRate || audio_.channelsOf(stream) != media::kChannels) return false;
        isFloat_ = audio_.formatOf(stream) == AAUDIO_FORMAT_PCM_FLOAT;
        if (!isFloat_ && audio_.formatOf(stream) != AAUDIO_FORMAT_PCM_I16) return false;
        audio_.setSize(stream, kAhead);
        started_ = false;
        return true;
    }

    void work() {
        stepForward();
        std::vector<float> block(kBlock * media::kChannels);
        while (!ends_) {
            if (!stream_ && !open()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            const size_t count = fill_(block.data(), kBlock);
            if (count == 0) std::this_thread::sleep_for(kLookAgain);
            else if (!write(block.data(), static_cast<int32_t>(count))) stream_.reset();  // the headphones were pulled out, or the like
        }
    }

    bool write(const float* samples, int32_t frames) {
        if (!started_ && audio_.start(stream_.get()) != AAUDIO_OK) return false;
        started_ = true;
        const void* data = samples;
        if (!isFloat_) {
            whole_.resize(static_cast<size_t>(frames) * media::kChannels);
            std::transform(samples, samples + whole_.size(), whole_.begin(), [](float sample) { return static_cast<int16_t>(std::clamp(sample, -1.0f, 1.0f) * 32767); });
            data = whole_.data();
        }
        const size_t size = media::kChannels * (isFloat_ ? sizeof(float) : sizeof(int16_t));
        for (int32_t done = 0; done < frames && !ends_;) {
            const aaudio_result_t took = audio_.write(stream_.get(), static_cast<const char*>(data) + static_cast<size_t>(done) * size, frames - done, kWriteWait);
            if (took < 0) return false;
            done += took;
        }
        gaps_ = audio_.gaps(stream_.get());
        return true;
    }

    const Functions& audio_;
    Fill fill_;
    StreamHandle stream_;  // of the thread, while there is one
    bool isFloat_ = true, started_ = false;
    std::vector<int16_t> whole_;
    std::atomic<bool> ends_{true};
    std::atomic<int> gaps_{0};
    std::thread thread_;
};

}  // namespace

std::unique_ptr<engine::AudioOutput> makeDeepSpeaker() {
    const Functions* const audio = Functions::get();
    return audio == nullptr ? nullptr : std::make_unique<DeepSpeaker>(*audio);
}

}  // namespace kortavo::platform

#endif
