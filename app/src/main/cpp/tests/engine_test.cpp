#include <fstream>
#include <new>

#include "captions/speech_finder.h"
#include "check.h"
#include "engine/asset_previews.h"
#include "engine/exact_frames.h"
#include "engine/exporter.h"
#include "engine/file_shelf.h"
#include "engine/light_copies.h"
#include "engine/preview_frames.h"
#include "engine/reverser.h"
#include "engine/transcription.h"
#include "fakes.h"

using namespace kortavo;

namespace {

Status exportTo(fakes::Device& device, const timeline::Project& project, const std::string& path, Progress& progress) {
    media::MovieFormat format = engine::formatFor(project, {.shortSide = 480, .framesPerSecond = 10});
    return engine::exportMovie(project, format, path, {device.library, device.writers, device.graphics}, progress);
}

// Says one word in the middle of what it hears.
class FakeTranscriber final : public captions::Transcriber {
public:
    captions::Speech heard;
    std::string id() const override { return "fake"; }
    std::string name() const override { return "Fake"; }
    std::string description() const override { return ""; }
    bool writesText() const override { return true; }
    Status transcribe(const captions::Speech& speech, const captions::Request&, Progress&, captions::TranscriptionWatch&, std::vector<captions::Transcript>& found) override {
        heard = speech;
        found.push_back({"en", {{kSecond, 2 * kSecond, "hello", {}}}});
        return Status::success();
    }
};

// The preview at a time, until the right picture is there. Null when it does not come.
media::FramePtr lookAt(engine::PreviewFrames& frames, const timeline::Project& project, Micros time, timeline::ClipId clip) {
    for (int i = 0; i < 2000; i++) {
        frames.request(project, render::planFrame(project, time), {});
        if (frames.settled()) return frames.frame(clip, timeline::AssetId::None, time);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return nullptr;
}

}  // namespace

TEST(a_split_clip_keeps_its_picture_and_its_decoder) {
    samples::FakeLibrary library;
    samples::ThreeClips movie;
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, movie.project, 4 * kSecond, movie.a) != nullptr);
    timeline::ClipId right = timeline::ClipId::None;
    CHECK(edit::split(movie.project, movie.a, 4 * kSecond, &right).ok());
    // At once, without waiting for any thread.
    frames.request(movie.project, render::planFrame(movie.project, 4 * kSecond), {});
    CHECK(frames.frame(right, timeline::AssetId::None, 4 * kSecond) != nullptr);
    CHECK_EQ(1, library.videosOpened.load());
}

TEST(a_video_in_many_pieces_needs_few_decoders) {
    samples::FakeLibrary library;
    samples::ThreeClips movie;
    engine::PreviewFrames frames(library, {});
    for (int i = 1; i < 30; i++) (void)edit::split(movie.project, movie.project.clipAt(movie.project.main(), i * kSecond)->id, i * kSecond);
    for (int i = 0; i < 30; i++) {
        const Micros time = i * kSecond + kSecond / 2;
        const auto frame = lookAt(frames, movie.project, time, movie.project.clipAt(movie.project.main(), time)->id);
        CHECK(frame != nullptr && frame->time == time % (10 * kSecond));
    }
    CHECK_EQ(1, library.videosOpened.load());
}

TEST(a_decoder_that_was_busy_is_asked_again) {
    samples::FakeLibrary library;
    const samples::ThreeClips movie;
    library.refusals = 2;
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, movie.project, kSecond, movie.a) != nullptr);
}

TEST(a_decoder_that_stops_is_replaced_and_the_preview_goes_on) {
    samples::FakeLibrary library;
    const samples::ThreeClips movie;
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, movie.project, 0, movie.a) != nullptr);
    library.failures = 2;
    for (int i = 1; i <= 5; i++) {
        const auto frame = lookAt(frames, movie.project, i * kSecond / 10, movie.a);
        CHECK(frame != nullptr && frame->time == i * kSecond / 10);
    }
    CHECK_EQ(3, library.videosOpened.load());
}

// The times of all pictures that are seen on the way to one that was asked for.
std::vector<Micros> seenOnTheWay(bool playing) {
    samples::FakeLibrary library;
    library.struggles = true;
    const samples::ThreeClips movie;
    engine::PreviewFrames frames(library, {});
    frames.setPlaying(playing);
    std::vector<Micros> seen;
    for (int i = 0; i < 20'000; i++) {
        frames.request(movie.project, render::planFrame(movie.project, 19 * kSecond / 10), {});
        const bool settled = frames.settled();
        const auto frame = frames.frame(movie.a, timeline::AssetId::None, 0);
        if (frame && (seen.empty() || seen.back() != frame->time)) seen.push_back(frame->time);
        if (settled) break;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return seen;
}

TEST(a_slow_decoder_does_not_play_the_way_to_where_a_finger_stopped) {
    const std::vector<Micros> seen = seenOnTheWay(false);
    CHECK(seen.size() <= 2);  // a rough one at once, and the right one
    CHECK_EQ(19 * kSecond / 10, seen.back());
}

TEST(a_slow_decoder_still_moves_while_the_movie_plays) {
    CHECK(seenOnTheWay(true).size() > 4);
}

TEST(an_export_goes_on_with_another_decoder) {
    fakes::Device device;
    device.library.failures = 1;
    const samples::ThreeClips movie;
    engine::ExactFrames exact(device.library, movie.project);
    CHECK(exact.frame(movie.a, movie.project.assets.front().id, kSecond) != nullptr);
    CHECK(!exact.missedOne());
}

TEST(large_videos_get_a_light_copy_that_only_the_preview_reads) {
    fakes::Device device;
    const std::string folder = files::join(device.folder.path(), "previews");
    std::atomic<int> ready{0};
    engine::LightCopies copies({device.library, device.writers, device.graphics}, folder, [&] { ready++; });
    const auto wait = [&] {
        for (int i = 0; i < 5000 && ready == 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    timeline::Asset large = samples::video("large.mp4", kSecond), small = samples::video("small.mp4", kSecond);
    large.width = 3840;
    large.height = 2160;

    CHECK_EQ(large.path, copies.fileOf(large));  // not wanted yet
    copies.want(engine::LightCopies::Wanted::ForLargeOnes);
    copies.hold(true);
    CHECK_EQ(small.path, copies.fileOf(small));
    CHECK_EQ(large.path, copies.fileOf(large));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK_EQ(0, ready.load());  // the movie plays
    copies.hold(false);
    wait();
    CHECK_EQ(1, ready.load());
    CHECK(files::exists(copies.fileOf(large)));
    CHECK(copies.fileOf(large).starts_with(folder));
    CHECK_EQ(size_t{30}, device.writers.written.pictures.size());
    copies.want(engine::LightCopies::Wanted::None);
    CHECK_EQ(large.path, copies.fileOf(large));
}

TEST(a_copy_that_was_stopped_or_failed_leaves_the_original) {
    fakes::Device device;
    device.library.slowMs = 5;
    engine::LightCopies copies({device.library, device.writers, device.graphics}, files::join(device.folder.path(), "previews"), {});
    copies.want(engine::LightCopies::Wanted::ForAll);
    const timeline::Asset large = samples::video("large.mp4");
    CHECK_EQ(large.path, copies.fileOf(large));
    copies.stop();
    CHECK(!copies.progress());
    device.writers.failAt = 3;
    for (int i = 0; i < 300; i++) {
        CHECK_EQ(large.path, copies.fileOf(large));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(!copies.progress());  // and is not tried for ever
}

TEST(a_copy_with_a_hole_is_not_kept) {
    fakes::Device device;
    std::atomic<int> ready{0};
    const std::string folder = files::join(device.folder.path(), "previews");
    engine::LightCopies copies({device.library, device.writers, device.graphics}, folder, [&] { ready++; });
    copies.want(engine::LightCopies::Wanted::ForAll);
    device.library.refusals = 1000;  // another app has all decoders
    const timeline::Asset large = samples::video("large.mp4", kSecond);
    for (int i = 0; i < 300 && ready == 0; i++) {
        CHECK_EQ(large.path, copies.fileOf(large));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(0, ready.load());
    CHECK(files::entriesOf(folder).empty());
}

TEST(a_video_that_cannot_be_read_is_not_reversed) {
    fakes::Device device;
    device.library.refusals = 1000;
    Progress progress;
    const std::string path = device.folder.path() + "/back.mp4";
    CHECK(!engine::reverse(samples::video(), 0, kSecond, path, {device.library, device.writers, device.graphics}, progress).ok());
    CHECK(!files::exists(path));
}

TEST(asking_for_pictures_never_waits_for_a_decoder) {
    samples::FakeLibrary library;
    library.slowMs = 60;
    timeline::Project project;
    for (int i = 0; i < 12; i++) edit::addMedia(project, edit::addAsset(project, samples::video("video " + std::to_string(i) + ".mp4", kSecond)), i * kSecond);
    engine::PreviewFrames frames(library, {});
    double longest = 0;
    for (int i = 0; i < 12; i++) {
        const auto begin = std::chrono::steady_clock::now();
        frames.request(project, render::planFrame(project, i * kSecond + 1), {});
        longest = std::max(longest, std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(longest < 0.04);
}

TEST(an_export_has_every_picture_and_all_the_sound) {
    fakes::Device device;
    const samples::ThreeClips movie;
    Progress progress;
    CHECK(exportTo(device, movie.project, device.folder.path() + "/movie.mp4", progress).ok());
    const fakes::Written& written = device.writers.written;
    CHECK(written.finished);
    CHECK_EQ(size_t{300}, written.pictures.size());
    CHECK_EQ(Micros{0}, written.pictures.front());
    CHECK_EQ(299 * kSecond / 10, written.pictures.back());
    CHECK_EQ(size_t{30} * media::kSampleRate, written.soundFrames);
    CHECK(written.loudest > 0.3f);
    CHECK_EQ(300, device.graphics.painted);
}

TEST(the_sound_of_an_export_lasts_until_its_end) {
    fakes::Device device;
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(2 * kSecond + 99'000)), 0);  // nearly another picture of 0.1 s
    Progress progress;
    CHECK(exportTo(device, project, device.folder.path() + "/movie.mp4", progress).ok());
    CHECK_EQ(static_cast<size_t>(media::timeToSamples(2 * kSecond + 99'000)), device.writers.written.soundFrames);
}

TEST(a_failed_or_cancelled_export_leaves_no_file) {
    const samples::ThreeClips movie;
    const auto exists = [](const std::string& path) { return files::read(path).has_value(); };
    {
        fakes::Device device;
        device.writers.failAt = 5;
        Progress progress;
        const std::string path = device.folder.path() + "/movie.mp4";
        CHECK_EQ(std::string("The disk is full"), exportTo(device, movie.project, path, progress).message());
        CHECK(!exists(path));
    }
    fakes::Device device;
    Progress progress;
    progress.cancel();
    const std::string path = device.folder.path() + "/movie.mp4";
    CHECK(exportTo(device, movie.project, path, progress).wasCancelled());
    CHECK(!exists(path));
}

TEST(sizes_of_an_export_are_even_and_keep_the_shape) {
    timeline::Project project;
    project.canvas.ratioWidth = 9;
    project.canvas.ratioHeight = 16;
    const media::MovieFormat format = engine::formatFor(project, {.shortSide = 1080});
    CHECK_EQ(1080, format.width);
    CHECK_EQ(1920, format.height);
    const media::MovieFormat small = engine::formatFor(project, {.shortSide = 480});
    CHECK(small.width % 2 == 0 && small.height % 2 == 0);
}

TEST(a_recognizer_hears_the_videos_at_its_own_rate) {
    fakes::Device device;
    const samples::ThreeClips movie;
    FakeTranscriber transcriber;
    captions::TranscriptionWatch watch;
    Progress progress;
    std::vector<captions::Transcript> found;
    CHECK(engine::transcribe(movie.project, false, transcriber, {}, device.library, progress, watch, found).ok());
    CHECK(std::abs(static_cast<int>(transcriber.heard.samples.size()) - 30 * captions::Speech::kRate) < captions::Speech::kRate / 10);
    CHECK_EQ(size_t{1}, found.size());
    const std::vector<captions::Cue>& cues = found.front().cues;
    CHECK_EQ(size_t{1}, cues.size());
    CHECK_EQ(std::string("hello"), cues.front().text);
    CHECK_EQ(kSecond, cues.front().start);
    CHECK_EQ(transcriber.heard.duration(), watch.state().duration);
    CHECK(watch.state().levels && !watch.state().levels->empty());
}

TEST(a_recognizer_does_not_hear_the_audio_tracks_unless_asked) {
    fakes::Device device;
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(5 * kSecond)), 0);
    FakeTranscriber transcriber;
    captions::TranscriptionWatch watch;
    Progress progress;
    std::vector<captions::Transcript> found;
    (void)engine::transcribe(project, false, transcriber, {}, device.library, progress, watch, found);
    for (const float sample : transcriber.heard.samples) {
        if (sample == 0) continue;
        CHECK(false && "music in what the recognizer hears");
        break;
    }
}

TEST(thumbnails_come_back_from_the_disk) {
    fakes::Device device;
    const std::string folder = files::join(device.folder.path(), "previews");
    timeline::Asset asset = samples::video();
    asset.id = timeline::AssetId{7};
    const auto waitFor = [](const auto& ask) {
        for (int i = 0; i < 2000 && !ask(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return ask() != nullptr;
    };
    {
        engine::PreviewCache cache(folder);
        Pixels red = Pixels::blank(20, 10);
        for (size_t i = 0; i < red.rgba.size(); i += 4) red.rgba[i] = 255;
        cache.add(asset, 3 * kSecond, red);
    }
    engine::AssetPreviews previews(device.library, device.graphics, folder, {});
    CHECK(waitFor([&] { return previews.thumbnail(asset, 3 * kSecond); }));
    CHECK_EQ(0, device.library.videosOpened.load());
    const auto kept = previews.thumbnail(asset, 3 * kSecond);
    CHECK(kept->width == 20 && kept->rgba[0] == 255 && kept->rgba[1] == 0);
    // Until it is made, the nearest one stands in for another.
    CHECK(previews.thumbnail(asset, 5 * kSecond) != nullptr);
}

TEST(nothing_else_uses_a_decoder_while_a_movie_plays) {
    using Work = engine::AssetPreviews::Work;
    fakes::Device device;
    const std::string folder = files::join(device.folder.path(), "held");
    const auto waitFor = [](const auto& ask) {
        for (int i = 0; i < 2000 && !ask(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return ask() != nullptr;
    };
    timeline::Asset asset = samples::video("video.mp4", 60 * kSecond);
    asset.id = timeline::AssetId{1};
    {
        engine::PreviewCache cache(folder);
        cache.add(asset, 3 * kSecond, Pixels::blank(20, 10));
    }
    engine::AssetPreviews previews(device.library, device.graphics, folder, {});
    previews.allow(Work::None);
    for (int i = 10; i < 20; i++) (void)previews.thumbnail(asset, i * kSecond);
    (void)previews.waveform(asset, 0, kSecond);
    CHECK(waitFor([&] { return previews.thumbnail(asset, 3 * kSecond); }));  // that is in the folder
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK_EQ(0, device.library.videosOpened.load());
    CHECK_EQ(0, device.library.opened.load());
    previews.allow(Work::Rough);
    CHECK(waitFor([&] { return previews.thumbnail(asset, 15 * kSecond); }));
    CHECK(waitFor([&] { return previews.waveform(asset, 0, kSecond)->pieces[0]; }));
    previews.allow(Work::All);
    CHECK(waitFor([&] { return engine::PreviewCache(folder).picture(asset, 15 * kSecond); }));  // the exact ones are kept
}

TEST(a_thumbnail_stays_when_no_decoder_is_free_for_a_better_one) {
    using Work = engine::AssetPreviews::Work;
    fakes::Device device;
    timeline::Asset asset = samples::video("video.mp4", 60 * kSecond);
    asset.id = timeline::AssetId{1};
    engine::AssetPreviews previews(device.library, device.graphics, files::join(device.folder.path(), "refused"), {});
    previews.allow(Work::Rough);
    std::shared_ptr<const Pixels> rough;
    for (int i = 0; i < 2000 && !(rough = previews.thumbnail(asset, 5 * kSecond)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(rough != nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));  // its decoder is given back
    device.library.refusals = 1;
    previews.allow(Work::All);
    for (int i = 0; i < 2000 && device.library.refusals > 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK_EQ(0, device.library.refusals.load());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(previews.thumbnail(asset, 5 * kSecond) == rough);
}

TEST(pictures_behind_one_that_was_cut_off_are_not_lost) {
    fakes::Device device;
    const std::string folder = files::join(device.folder.path(), "cut");
    timeline::Asset asset = samples::video();
    asset.id = timeline::AssetId{1};
    engine::PreviewCache(folder).add(asset, kSecond, Pixels::blank(20, 10));
    engine::PreviewCache(folder).add(asset, 2 * kSecond, Pixels::blank(20, 10));
    // The program ended while the second one was written.
    const std::string file = std::filesystem::directory_iterator(folder)->path().string();
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 7);
    engine::PreviewCache(folder).add(asset, 3 * kSecond, Pixels::blank(20, 10));
    engine::PreviewCache cache(folder);
    CHECK(cache.picture(asset, kSecond) != nullptr);
    CHECK(cache.picture(asset, 2 * kSecond) == nullptr);
    CHECK(cache.picture(asset, 3 * kSecond) != nullptr);
}

TEST(an_export_tells_the_screen_where_it_is) {
    fakes::Device device;
    samples::ThreeClips movie;
    engine::ExportWatch watch;
    Progress progress;
    const media::MovieFormat format = engine::formatFor(movie.project, {.shortSide = 480, .framesPerSecond = 10});
    CHECK(engine::exportMovie(movie.project, format, device.folder.path() + "/movie.mp4", {device.library, device.writers, device.graphics, &watch}, progress).ok());
    const engine::ExportWatch::State state = watch.state();
    CHECK(state.frames == movie.project.duration() * 10 / kSecond && state.frame == state.frames);
    CHECK(state.picture != nullptr && state.picture->height == 320);
}

namespace {

// Plays a video as the preview does: a new time with every frame of the screen. Tells what was seen, and when.
struct Seen {
    std::vector<Micros> times;
    Micros longestStill = 0;
};
Seen playFrom(engine::PreviewFrames& frames, const timeline::Project& project, timeline::ClipId clip, Micros from, Micros length, const std::function<Micros(int)>& jitter) {
    Seen seen;
    const auto begin = std::chrono::steady_clock::now();
    Micros changed = 0;
    frames.setPlaying(true);
    for (int i = 0;; i++) {
        const Micros gone = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - begin).count();
        if (gone > length) break;
        frames.request(project, render::planFrame(project, from + gone + jitter(i)), {});
        const auto frame = frames.frame(clip, timeline::AssetId::None, 0);
        if (frame && (seen.times.empty() || seen.times.back() != frame->time)) {
            seen.times.push_back(frame->time);
            changed = gone;
        }
        seen.longestStill = std::max(seen.longestStill, gone - changed);
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    frames.setPlaying(false);
    return seen;
}

timeline::Project longVideo(timeline::ClipId& clip) {
    timeline::Project project;
    clip = edit::insertIntoMain(project, edit::addAsset(project, samples::video("video.mp4", 60 * kSecond)), 0);
    return project;
}

}  // namespace

TEST(a_clock_that_trembles_does_not_send_the_decoder_back) {
    samples::FakeLibrary library;
    library.phone = samples::PhoneDecoder::Traits{.between = 300, .takes = std::chrono::milliseconds(3), .seekTakes = std::chrono::milliseconds(30)};
    timeline::ClipId clip{};
    const timeline::Project project = longVideo(clip);
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, project, 9 * kSecond, clip) != nullptr);
    const int before = library.seeks;
    const Seen seen = playFrom(frames, project, clip, 9 * kSecond, kSecond, [](int i) { return i % 3 == 0 ? -60'000 : 0; });
    CHECK_EQ(before, library.seeks.load());
    CHECK(std::is_sorted(seen.times.begin(), seen.times.end()));
    CHECK(seen.times.size() > 15);
}

TEST(playing_from_another_place_never_runs_in_circles) {
    // Ten seconds between two sync points, and a decoder hardly faster than the movie.
    for (const Micros to : {4 * kSecond, 19 * kSecond}) {
        samples::FakeLibrary library;
        library.phone = samples::PhoneDecoder::Traits{.between = 300, .takes = std::chrono::milliseconds(6), .seekTakes = std::chrono::milliseconds(60)};
        timeline::ClipId clip{};
        const timeline::Project project = longVideo(clip);
        engine::PreviewFrames frames(library, {});
        (void)playFrom(frames, project, clip, 12 * kSecond, kSecond / 2, [](int) { return 0; });
        library.seeks = 0;
        const Seen seen = playFrom(frames, project, clip, to, 2 * kSecond, [](int) { return 0; });
        CHECK(library.seeks <= 2);
        CHECK(seen.times.size() > 5);
        // It goes back at most once, from the place before to where it begins anew, and then only on.
        const auto back = std::is_sorted_until(seen.times.begin(), seen.times.end());
        CHECK(std::is_sorted(back, seen.times.end()));
        CHECK(seen.times.back() > to + kSecond);
    }
}

TEST(a_finger_that_goes_back_sees_pictures_all_the_way) {
    samples::FakeLibrary library;
    library.phone = samples::PhoneDecoder::Traits{.between = 300, .takes = std::chrono::milliseconds(2), .seekTakes = std::chrono::milliseconds(20)};
    timeline::ClipId clip{};
    const timeline::Project project = longVideo(clip);
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, project, 19 * kSecond, clip) != nullptr);
    std::vector<Micros> off;
    for (int i = 0; i < 180; i++) {
        const Micros time = 19 * kSecond - i * kSecond / 30;
        frames.request(project, render::planFrame(project, time), {});
        off.push_back(std::llabs(frames.frame(clip, timeline::AssetId::None, 0)->time - time));
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    CHECK(*std::max_element(off.begin(), off.end()) < 4 * kSecond);
    const auto last = lookAt(frames, project, 13 * kSecond, clip);
    CHECK(last && std::llabs(last->time - 13 * kSecond) <= kSecond / 30);
}

namespace {

size_t piecesOf(const audio::Waveform& waveform) {
    return static_cast<size_t>(std::count_if(waveform.pieces.begin(), waveform.pieces.end(), [](const auto& piece) { return piece != nullptr; }));
}

template <typename Ask>
bool soon(Ask ask) {
    for (int i = 0; i < 3000 && !ask(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return ask();
}

// Ten minutes of sound, and what draws it.
struct LongSound {
    fakes::Device device;
    timeline::Asset asset = samples::music(600 * kSecond);
    std::string folder = files::join(device.folder.path(), "sounds");
    engine::PreviewCache cache{folder};
    std::function<void()> wake;

    LongSound() {
        asset.id = timeline::AssetId{1};
        asset.path = files::join(device.folder.path(), "music.mp3");
        device.library.files["music.mp3"] = asset;
    }
};

}  // namespace

TEST(only_the_part_of_a_waveform_that_is_seen_is_made) {
    LongSound sound;
    engine::Waveforms waveforms(sound.device.library, sound.cache, sound.wake);
    waveforms.allow(engine::PreviewWork::Rough);
    const auto ask = [&] { return waveforms.waveform(sound.asset, 305 * kSecond, 315 * kSecond); };
    CHECK_EQ(size_t{60}, ask()->pieces.size());
    CHECK(soon([&] { return ask()->pieces[30] && ask()->pieces[31]; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK_EQ(size_t{2}, piecesOf(*ask()));
    CHECK_EQ(1, sound.device.library.opened.load());
    // When nobody touches the screen the rest follows.
    waveforms.allow(engine::PreviewWork::All);
    CHECK(soon([&] { return piecesOf(*ask()) == 60; }));
    CHECK(std::fabs(ask()->between(0, 600 * kSecond)->peak - 0.5f) < 0.01f);
}

TEST(waveforms_come_back_from_the_disk_even_while_a_movie_plays) {
    LongSound sound;
    {
        engine::Waveforms waveforms(sound.device.library, sound.cache, sound.wake);
        waveforms.allow(engine::PreviewWork::Rough);
        CHECK(soon([&] { return waveforms.waveform(sound.asset, 0, 15 * kSecond)->pieces[1] != nullptr; }));
    }
    // The program ended while a piece was written.
    for (const auto& entry : std::filesystem::directory_iterator(sound.folder)) std::ofstream(entry.path(), std::ios::binary | std::ios::app) << "half";
    const int opened = sound.device.library.opened;
    {
        engine::Waveforms waveforms(sound.device.library, sound.cache, sound.wake);
        waveforms.allow(engine::PreviewWork::None);
        const auto ask = [&] { return waveforms.waveform(sound.asset, 0, 25 * kSecond); };
        CHECK(soon([&] { return piecesOf(*ask()) == 2; }));
        CHECK_EQ(opened, sound.device.library.opened.load());
        waveforms.allow(engine::PreviewWork::Rough);
        CHECK(soon([&] { return ask()->pieces[2] != nullptr; }));
    }
    audio::Waveform kept{std::vector<std::shared_ptr<const audio::Waveform::Piece>>(60)};
    engine::PreviewCache(sound.folder).restore(sound.asset, kept);
    CHECK_EQ(size_t{3}, piecesOf(kept));
}

TEST(a_waveform_is_tried_again_when_the_decoder_fails) {
    LongSound sound;
    sound.device.library.soundBreaks = 1;
    engine::Waveforms waveforms(sound.device.library, sound.cache, sound.wake);
    CHECK(soon([&] { return waveforms.waveform(sound.asset, 0, kSecond)->pieces[0] != nullptr; }));
    CHECK(waveforms.waveform(sound.asset, 0, kSecond)->between(0, kSecond)->peak > 0.4f);
}

TEST(slow_motion_plays_with_the_picture_that_comes_next) {
    samples::FakeLibrary library;
    library.phone = samples::PhoneDecoder::Traits{.between = 300, .takes = std::chrono::milliseconds(3), .seekTakes = std::chrono::milliseconds(30)};
    timeline::ClipId clip{};
    timeline::Project project = longVideo(clip);
    edit::setSpeed(project, clip, 0.25);
    engine::PreviewFrames frames(library, {});
    CHECK(lookAt(frames, project, 4 * kSecond, clip) != nullptr);
    CHECK(!frames.pair(clip, timeline::AssetId::None, 0).after);
    project.clip(clip)->as<timeline::MediaContent>()->smooth = true;
    CHECK(lookAt(frames, project, 4 * kSecond, clip) != nullptr);  // the same moment, now with the one after it
    const media::FramePair pair = frames.pair(clip, timeline::AssetId::None, 0);
    CHECK(pair.after && pair.before->time <= kSecond + media::kFrameTolerance && pair.after->time > kSecond);
    const int before = library.seeks;
    const Seen seen = playFrom(frames, project, clip, 4 * kSecond, kSecond, [](int i) { return i % 3 == 0 ? -20'000 : 0; });
    CHECK(library.seeks <= before + 1);
    CHECK(std::is_sorted(seen.times.begin(), seen.times.end()));
    CHECK(seen.times.size() > 5);
    engine::ExactFrames exact(library, project);
    const media::FramePair written = exact.pair(clip, project.assets.front().id, kSecond + kSecond / 60);
    CHECK(written.after && written.partOf(kSecond + kSecond / 60) > 0.3f);
}

TEST(a_file_that_needs_too_much_memory_is_only_missing) {
    std::atomic<int> woken{0};
    engine::FileShelf<int> shelf([](const std::string& path) -> std::shared_ptr<const int> {
        if (path == "huge") throw std::bad_alloc();
        return std::make_shared<const int>(7);
    }, [&woken] { woken++; });
    shelf.keepOnly({"huge", "small"});
    CHECK(shelf.wait("huge") == nullptr && shelf.find("huge") == nullptr);
    CHECK_EQ(7, *shelf.wait("small"));
    CHECK_EQ(2, woken.load());  // the screen looks again in both cases
}
