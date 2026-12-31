#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

#include "base/files.h"
#include "edit/operations.h"
#include "media/frame_walk.h"
#include "media/media_library.h"

// Projects and files that tests share.
namespace samples {

using namespace kortavo;

inline timeline::Asset video(const std::string& path = "video.mp4", Micros duration = 10 * kSecond, bool sound = true) {
    return {timeline::AssetId::None, timeline::AssetKind::Video, path, path, duration, 1920, 1080, sound};
}
inline timeline::Asset music(Micros duration = 60 * kSecond) {
    return {timeline::AssetId::None, timeline::AssetKind::Audio, "music.mp3", "music.mp3", duration, 0, 0, true};
}

// Three videos of 10 s each on the main track.
struct ThreeClips {
    timeline::Project project;
    timeline::ClipId a, b, c;

    ThreeClips() {
        const auto file = edit::addAsset(project, video());
        a = edit::insertIntoMain(project, file, 0);
        b = edit::insertIntoMain(project, file, 100 * kSecond);
        c = edit::insertIntoMain(project, file, 100 * kSecond);
    }
};

// A tone of 440 Hz at half the loudness, on both channels.
class ToneReader final : public media::AudioReader {
public:
    // `stallMs`: how long it now and then takes, once for each half second of sound. `breaks`: how many decoders fail.
    explicit ToneReader(Micros duration, int stallMs = 0, std::atomic<int>* breaks = nullptr) : end_(media::timeToSamples(duration)), stallMs_(stallMs), breaks_(breaks) {}

    bool failed() const override { return failed_; }

    void seek(Micros time) override { at_ = media::timeToSamples(time); }
    size_t read(float* samples, size_t frames) override {
        if (breaks_ != nullptr && *breaks_ > 0) {
            --*breaks_;
            failed_ = true;
        }
        if (failed_) return 0;
        if (stallMs_ > 0 && at_ / (media::kSampleRate / 2) != (at_ + static_cast<int64_t>(frames)) / (media::kSampleRate / 2)) std::this_thread::sleep_for(std::chrono::milliseconds(stallMs_));
        size_t done = 0;
        for (; done < frames && at_ < end_; done++, at_++) {
            const auto t = static_cast<double>(at_) / media::kSampleRate;
            samples[done * 2] = samples[done * 2 + 1] = static_cast<float>(0.5 * std::sin(2 * std::numbers::pi * 440 * t));
        }
        return done;
    }

private:
    int64_t at_ = 0, end_;
    int stallMs_;
    std::atomic<int>* breaks_;
    bool failed_ = false;
};

// A picture that says which moment it is.
class CountingVideo final : public media::VideoReader {
public:
    explicit CountingVideo(int slowMs = 0, std::atomic<int>* failures = nullptr) : slowMs_(slowMs), failures_(failures) {}
    media::FramePtr frameAt(Micros time) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(slowMs_));
        if (failures_ != nullptr && *failures_ > 0 && time > 0) {
            --*failures_;
            return nullptr;
        }
        auto frame = std::make_shared<media::PixelFrame>(Pixels::blank(16, 9));
        frame->time = time;
        return frame;
    }

private:
    int slowMs_;
    std::atomic<int>* failures_;
};

// One of a phone that cannot keep up: it begins at a whole picture every 2 s, and gets a tenth of a second further while
// somebody is patient.
class StrugglingVideo final : public media::VideoReader {
public:
    media::FramePtr frameAt(Micros time) override { return at(time); }
    media::FramePtr frameBy(Micros time, std::chrono::milliseconds, bool& there) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        if (time < at_) at_ = time - time % (2 * kSecond);
        there = at_ + kSecond / 10 >= time;
        return at(there ? time : at_ + kSecond / 10);
    }
    media::FramePtr frameNear(Micros time) override { return at(time - time % (2 * kSecond)); }

private:
    media::FramePtr at(Micros time) {
        at_ = time;
        auto frame = std::make_shared<media::PixelFrame>(Pixels::blank(16, 9));
        frame->time = time;
        return frame;
    }

    Micros at_ = 0;
};

// How a phone decodes: only from sync points on, one picture after the other, each of which takes its time.
class PhoneDecoder final : public media::PictureDecoder {
public:
    struct Traits {
        Micros every = kSecond / 30, begins = 0, length = 60 * kSecond;
        int64_t between = 60;       // pictures from one sync point to the next
        int64_t leftOut = 0;        // after a seek, pictures that do not come
        std::chrono::microseconds takes{0}, seekTakes{0};
    };
    explicit PhoneDecoder(Traits traits) : traits_(traits) {}

    std::atomic<int> seeks{0};
    std::vector<Micros> shown;

    std::optional<Picture> next() override {
        std::this_thread::sleep_for(traits_.takes);
        const Micros time = traits_.begins + at_ * traits_.every;
        if (time >= traits_.length) return std::nullopt;
        at_++;
        return Picture{time, 0};
    }
    bool failed() const override { return false; }
    media::FramePtr show(const Picture& picture) override {
        shown.push_back(picture.time);
        auto frame = std::make_shared<media::PixelFrame>(Pixels::blank(16, 9));
        frame->time = picture.time;
        return frame;
    }
    void drop(const Picture&) override {}
    void seek(Micros time) override {
        std::this_thread::sleep_for(traits_.seekTakes);
        seeks++;
        at_ = syncAt(time) + traits_.leftOut;
    }
    Micros syncBefore(Micros time) override { return traits_.begins + syncAt(time) * traits_.every; }

private:
    int64_t syncAt(Micros time) const {
        const int64_t picture = std::max<Micros>(time - traits_.begins, 0) / traits_.every;
        return picture - picture % traits_.between;
    }

    Traits traits_;
    int64_t at_ = 0;
};

// A video as the phone reads it.
class PhoneVideo final : public media::VideoReader {
public:
    PhoneVideo(PhoneDecoder::Traits traits, std::atomic<int>& seeks) : decoder_(traits), seeks_(seeks) {}
    media::FramePtr frameAt(Micros time) override {
        bool there = false;
        return count(walk_.to(time, std::nullopt, there));
    }
    media::FramePtr frameBy(Micros time, std::chrono::milliseconds patience, bool& there) override { return count(walk_.to(time, std::chrono::steady_clock::now() + patience, there)); }
    media::FramePtr frameNear(Micros time) override { return count(walk_.near(time)); }
    media::FramePtr frameAfter() override { return count(walk_.after()); }

private:
    media::FramePtr count(media::FramePtr frame) {
        seeks_ += decoder_.seeks.exchange(0);
        return frame;
    }

    PhoneDecoder decoder_;
    media::FrameWalk walk_{decoder_};
    std::atomic<int>& seeks_;
};

// "video.mp4" of "/a/b/video 2.mp4", a copy.
inline std::string originalName(const std::string& path) {
    const std::string name = files::nameOf(path);
    const size_t space = name.find(' ');
    return space == std::string::npos ? name : name.substr(0, space) + name.substr(name.find('.', space));
}

// Knows files by their name, wherever they are.
class FakeLibrary final : public media::MediaLibrary {
public:
    std::map<std::string, timeline::Asset> files;
    std::atomic<int> opened{0};
    std::atomic<int> videosOpened{0}, refusals{0};  // refusals: how many times no decoder is free
    std::atomic<int> failures{0};                    // how many times a decoder stops in the middle of a video
    std::atomic<int> soundBreaks{0};                 // the same for sound
    int soundStallMs = 0;                            // now and then it waits so long for sound
    bool struggles = false;                          // decoders cannot keep up
    std::optional<PhoneDecoder::Traits> phone;       // read as a phone does
    std::atomic<int> seeks{0};                       // of those
    int slowMs = 0;                                  // a frame takes
    std::vector<std::string> paths;                  // of the videos opened

    FakeLibrary() {
        files["video.mp4"] = video();
        files["music.mp3"] = music();
    }

    Status probe(const std::string& path, timeline::Asset& asset) override {
        const auto found = files.find(originalName(path));
        if (found == files.end()) return Status::failure("No such file");
        asset = found->second;
        return Status::success();
    }
    std::unique_ptr<media::VideoReader> openVideo(const std::string& path) override {
        if (refusals > 0) {
            refusals--;
            return nullptr;
        }
        videosOpened++;
        {
            const std::lock_guard lock(mutex_);
            paths.push_back(path);
        }
        if (phone) return std::make_unique<PhoneVideo>(*phone, seeks);
        if (struggles) return std::make_unique<StrugglingVideo>();
        return std::make_unique<CountingVideo>(slowMs, &failures);
    }
    std::unique_ptr<media::AudioReader> openAudio(const std::string& path) override {
        opened++;
        const auto found = files.find(originalName(path));
        if (found == files.end()) return nullptr;
        return std::make_unique<ToneReader>(found->second.duration, soundStallMs, &soundBreaks);
    }
    media::FramePtr decodeImage(std::string_view, int) override { return std::make_shared<media::PixelFrame>(Pixels::blank(4, 4)); }
    media::FramePtr loadImage(const std::string&) override { return std::make_shared<media::PixelFrame>(Pixels::blank(8, 8)); }

private:
    std::mutex mutex_;
};

}  // namespace samples
