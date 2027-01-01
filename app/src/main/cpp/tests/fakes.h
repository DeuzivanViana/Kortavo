#pragma once

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "base/files.h"
#include "samples.h"
#include "studio/tools.h"
#include "studio/worker.h"

// A phone without screen, codecs, loudspeaker or microphone, for what is above them.
namespace fakes {

// Empty, and gone in the end.
struct TempFolder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "kortavo-tests";
    TempFolder() { std::filesystem::remove_all(path); }
    ~TempFolder() { std::filesystem::remove_all(path); }
};

using namespace kortavo;

// A folder that is gone after the test.
class TemporaryFolder {
public:
    TemporaryFolder() {
        static int count = 0;
        path_ = (std::filesystem::temp_directory_path() / ("kortavo-test-" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + '-' + std::to_string(count++))).string();
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TemporaryFolder() { std::filesystem::remove_all(path_); }
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

// Paints nothing, but asks for the pictures it would need, counts, and says that each layer is half as large as the canvas.
class CountingPainter final : public render::FramePainter {
public:
    explicit CountingPainter(std::atomic<int>& painted) : painted_(painted) {}
    void paint(const render::FramePlan& plan, media::FrameProvider& frames, int, int) override {
        painted_++;
        for (const render::NeededFrame& needed : render::neededFrames(plan)) (void)frames.frame(needed.clip, needed.source.asset, needed.source.time);
        outlines_.clear();
        for (const render::Step& step : plan.steps) {
            if (const auto* drawn = std::get_if<render::DrawLayer>(&step)) outlines_.push_back({drawn->layer.clip, drawn->layer.x, drawn->layer.y, 0.5f, 0.5f, 0});
        }
    }
    unsigned texture() const override { return 1; }
    void copyTo(unsigned, int, int) override {}
    Pixels copy(int width, int height) override { return Pixels::blank(width, height); }
    const std::vector<render::Outline>& outlines() const override { return outlines_; }

private:
    std::atomic<int>& painted_;
    std::vector<render::Outline> outlines_;
};

class GrayOffscreen final : public engine::OffscreenPainter {
public:
    explicit GrayOffscreen(std::atomic<int>* painted = nullptr) : painted_(painted) {}
    Pixels paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) override {
        if (painted_ != nullptr) ++*painted_;
        for (const render::NeededFrame& needed : render::neededFrames(plan)) (void)frames.frame(needed.clip, needed.source.asset, needed.source.time);
        return Pixels::blank(width, height);
    }

private:
    std::atomic<int>* painted_;
};

class FakeGraphics final : public engine::Graphics {
public:
    std::atomic<int> painted{0}, small{0};  // small: without a window
    std::unique_ptr<render::FramePainter> makePainter() override { return std::make_unique<CountingPainter>(painted); }
    std::unique_ptr<engine::OffscreenPainter> makeOffscreen() override { return std::make_unique<GrayOffscreen>(&small); }
    std::string name() const override { return "Test chip"; }
};

// What a movie was made of.
struct Written {
    std::vector<Micros> pictures;
    size_t soundFrames = 0;
    float loudest = 0;
    bool finished = false;
};

class FakeWriter final : public media::MovieWriter {
public:
    FakeWriter(std::string path, Written& written, int failAt) : path_(std::move(path)), written_(written), failAt_(failAt) { (void)files::write(path_, "unfinished"); }
    unsigned beginFrame() override { return 0; }
    Status endFrame(Micros time) override {
        written_.pictures.push_back(time);
        return failAt_ > 0 && static_cast<int>(written_.pictures.size()) >= failAt_ ? Status::failure("The disk is full") : Status::success();
    }
    Status addSound(const float* samples, size_t frames) override {
        written_.soundFrames += frames;
        for (size_t i = 0; i < frames * 2; i++) written_.loudest = std::max(written_.loudest, std::abs(samples[i]));
        return Status::success();
    }
    Status finish() override {
        written_.finished = true;
        return Status::success();
    }

private:
    std::string path_;
    Written& written_;
    int failAt_;
};

class FakeWriters final : public media::MovieWriterFactory {
public:
    Written written;
    int failAt = 0;  // the first picture that cannot be written
    std::unique_ptr<media::MovieWriter> create(const std::string& path, const media::MovieFormat&, Status&) override {
        return std::make_unique<FakeWriter>(path, written, failAt);
    }
    std::string encoderName(media::VideoCodec) override { return "a test"; }
};

// A phone nobody can hear.
class SilentOutput final : public engine::AudioOutput {
public:
    bool start(Fill) override { return false; }
    void stop() override {}
    Micros latency() const override { return 0; }
};

class NoRecorder final : public engine::SoundRecorder {
public:
    void start(const std::string&, std::function<void(const Status&)> started) override { started(Status::failure("No microphone")); }
    Status stop() override { return Status::success(); }
    float level() const override { return 0; }
};

class FakeGallery final : public studio::Gallery {
public:
    std::atomic<studio::GalleryAccess> allowed = studio::GalleryAccess::None;
    std::vector<studio::GalleryItem> items;
    studio::GalleryAccess answer = studio::GalleryAccess::All;  // of the user, when asked
    std::atomic<int> pictures = 0;

    studio::GalleryAccess access() const override { return allowed; }
    void ask() override { allowed = answer; }
    std::vector<studio::GalleryItem> list() override { return items; }
    Pixels picture(const studio::GalleryItem&, int side) override {
        pictures++;
        return Pixels::blank(side, side);
    }
};

class FakePhone final : public studio::Phone {
public:
    std::vector<studio::PickedFile> choice;  // what the user picks
    std::string copied, page;
    std::string served = "lmgg and more";  // what a download brings
    bool bars = false;
    std::string shared, saved;               // the contents of the last ones
    std::vector<float> copying;              // how far the work was in the middle of each copy
    float publishing = -1;                   // and when the gallery got something
    std::function<void(Progress&)> onCopy;   // in the middle of a copy
    std::function<void()> onPublish;         // while the gallery gets something
    std::vector<studio::PickedFile> handed;  // by another app
    std::vector<int> worked;                 // the percents of the last work
    std::string ended;                       // how it was told to end
    bool asked = false;                      // whether it may be told
    FakeGallery pictures;
    bool hasGallery = false;

    studio::Gallery* gallery() override { return hasGallery ? &pictures : nullptr; }

    void pick(studio::PickKind, bool, std::function<void(std::vector<studio::PickedFile>)> picked) override {
        if (!choice.empty()) picked(choice);
    }
    Status copy(const std::string& source, const std::string& path, Progress& progress) override {
        progress.report(0.5);
        copying.push_back(progress.fraction());
        if (onCopy) onCopy(progress);
        return progress.cancelled() ? Status::cancelled() : files::write(path, source);
    }
    Status publish(const std::string&, Progress& progress, std::string& place) override {
        progress.report(0);
        publishing = progress.fraction();
        if (onPublish) onPublish();
        place = "Gallery";
        return Status::success();
    }
    Status saveAs(const std::string& path) override {
        saved = files::read(path).value_or("");
        return Status::success();
    }
    Status share(const std::string& path) override {
        shared = path;
        return Status::success();
    }
    Status savePicture(const Pixels&, const std::string& path) override { return files::write(path, "picture"); }
    void tick() override {}
    void keepAwake(bool) override {}
    void showSystemBars(bool shown, Color) override { bars = shown; }
    bool prefersDark() const override { return true; }
    std::string clipboard() const override { return copied; }
    void setClipboard(const std::string& text) override { copied = text; }
    std::string language() const override { return "pt"; }
    Status download(const std::string& address, const std::string& path, Progress&) override {
        page = address;
        return files::write(path, served);
    }
    std::vector<studio::PickedFile> handedOver() override { return std::exchange(handed, {}); }
    void showWork(const std::string&, int percent) override { worked.push_back(percent); }
    void endWork(const std::string& title, const std::string& text) override { ended = title + ": " + text; }
    void askToNotify() override { asked = true; }
    Status openPage(const std::string& address) override {
        page = address;
        return Status::success();
    }
};

struct Device {
    TemporaryFolder folder;
    samples::FakeLibrary library;
    FakeWriters writers;
    FakeGraphics graphics;
    SilentOutput output;
    NoRecorder recorder;
    storage::ProjectStore store{folder.path()};
    storage::ProjectStore templates{files::join(folder.path(), "templates")};
    FakePhone phone;
    storage::PreferencesFile preferences{files::join(folder.path(), "preferences.json")};
    storage::Shelf shelf{files::join(folder.path(), "shelf.json")};
    storage::BackdropStyles backdropStyles{files::join(folder.path(), "backgrounds.json")};
    storage::UserFonts fonts{files::join(folder.path(), "fonts")};

    studio::Tools tools(captions::Transcribers transcribers = {}) {
        return {library, writers, graphics, output, recorder, store, templates, phone, preferences, shelf, backdropStyles, fonts, std::move(transcribers), [] {}};
    }
};

// Until all work is done.
inline void finish(studio::Worker& worker) {
    worker.update();
    while (worker.busy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        worker.update();
    }
}

}  // namespace fakes
