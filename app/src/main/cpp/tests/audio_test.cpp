#include <cmath>
#include <mutex>
#include <numbers>
#include <thread>

#include "audio/analysis.h"
#include "audio/mixer.h"
#include "audio/rhythm.h"
#include "check.h"
#include "edit/groups.h"
#include "engine/player.h"
#include "samples.h"

using namespace kortavo;
using namespace kortavo::audio;

namespace {

float loudest(const std::vector<float>& samples, size_t from, size_t to) {
    float most = 0;
    for (size_t i = from; i < to; i++) most = std::max(most, std::fabs(samples[i]));
    return most;
}

// The pitch, from how often the left channel goes up through zero.
double pitchOf(const std::vector<float>& samples) {
    int rises = 0;
    for (size_t i = 2; i < samples.size(); i += 2) rises += samples[i - 2] <= 0 && samples[i] > 0;
    return rises / (static_cast<double>(samples.size()) / 2 / media::kSampleRate);
}

std::vector<float> stretched(double speed, bool keepPitch) {
    samples::ToneReader tone(60 * kSecond);
    TimeStretcher stretcher(speed, keepPitch);
    std::vector<float> all, block(1000 * 2);
    for (int i = 0; i < 96; i++) {
        stretcher.read([&](float* out, size_t frames) { return tone.read(out, frames); }, block.data(), 1000);
        all.insert(all.end(), block.begin(), block.end());
    }
    return all;
}

}  // namespace

TEST(a_faster_clip_keeps_its_pitch_when_asked_to) {
    for (const double speed : {0.5, 1.7, 3.0}) {
        CHECK(std::fabs(pitchOf(stretched(speed, true)) - 440) < 9);
        CHECK(std::fabs(pitchOf(stretched(speed, false)) - 440 * speed) < 5);
    }
}

TEST(sound_follows_a_speed_curve_without_drifting) {
    timeline::Project project;
    const auto song = edit::addMedia(project, edit::addAsset(project, samples::music(8 * kSecond)), 0);
    edit::setSpeedCurve(project, song, {{0, 0.5}, {4 * kSecond, 3}, {8 * kSecond, 0.5}});
    const Micros length = project.clip(song)->duration;
    samples::FakeLibrary library;
    for (const bool keepPitch : {true, false}) {
        project.clip(song)->as<timeline::MediaContent>()->keepPitch = keepPitch;
        Mixer mixer(library);
        std::vector<float> all(static_cast<size_t>(media::timeToSamples(length + kSecond)) * 2);
        for (size_t at = 0; at + 1024 <= all.size() / 2; at += 1024) mixer.mix(project, media::samplesToTime(static_cast<int64_t>(at)), all.data() + at * 2, 1024);
        const auto sampleAt = [](Micros time) { return static_cast<size_t>(media::timeToSamples(time)) * 2; };
        CHECK(loudest(all, sampleAt(length - kSecond / 5), sampleAt(length - kSecond / 50)) > 0.4f);
        CHECK_EQ(0.0f, loudest(all, sampleAt(length + kSecond / 100), all.size()));
        const auto pitchFrom = [&](Micros from) { return pitchOf({all.begin() + static_cast<std::ptrdiff_t>(sampleAt(from)), all.begin() + static_cast<std::ptrdiff_t>(sampleAt(from + kSecond / 5))}); };
        const double middle = pitchFrom(length / 2 - kSecond / 10), start = pitchFrom(kSecond / 20);
        CHECK(std::fabs(middle - (keepPitch ? 440 : 440 * 2.8)) < (keepPitch ? 25 : 90));
        CHECK(std::fabs(start - (keepPitch ? 440 : 250)) < (keepPitch ? 25 : 30));
    }
}

TEST(stretched_sound_stays_as_loud) {
    const std::vector<float> sound = stretched(1.5, true);
    CHECK(loudest(sound, 0, sound.size()) < 0.52f);
    for (size_t at = 0; at + 4000 < sound.size(); at += 4000) CHECK(loudest(sound, at, at + 4000) > 0.42f);
}

TEST(the_mixer_plays_clips_at_their_time_and_volume) {
    timeline::Project project;
    const auto song = edit::addMedia(project, edit::addAsset(project, samples::music(4 * kSecond)), kSecond);
    project.clip(song)->sound.volume = 0.5f;
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> second(media::kSampleRate * 2);
    mixer.mix(project, 0, second.data(), media::kSampleRate);
    CHECK_EQ(0.0f, loudest(second, 0, second.size()));
    mixer.mix(project, kSecond, second.data(), media::kSampleRate);
    CHECK(std::fabs(loudest(second, 48000, 96000) - 0.25f) < 0.01f);
    mixer.mix(project, 5 * kSecond, second.data(), media::kSampleRate);
    CHECK_EQ(0.0f, loudest(second, 0, second.size()));
}

TEST(a_file_is_opened_once_while_it_plays_on) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music()), 0);
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> block(1024 * 2);
    for (int i = 0; i < 100; i++) mixer.mix(project, media::samplesToTime(i * 1024), block.data(), 1024);
    CHECK_EQ(1, library.opened);
    // Going to another place in it is quicker than opening it again.
    mixer.mix(project, 5 * kSecond, block.data(), 1024);
    CHECK_EQ(1, library.opened);
    CHECK(loudest(block, 0, block.size()) > 0.4f);
}

TEST(loud_mixes_are_turned_down_and_not_cut) {
    timeline::Project project;
    const auto song = edit::addAsset(project, samples::music());
    for (int i = 0; i < 6; i++) edit::addMedia(project, song, 0);
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> second(media::kSampleRate * 2);
    mixer.mix(project, kSecond, second.data(), media::kSampleRate);
    const float most = loudest(second, 0, second.size());
    CHECK(most > 0.9f && most <= 1.0f);
}

TEST(fades_go_from_silence_to_silence) {
    timeline::Clip clip;
    clip.duration = 4 * kSecond;
    clip.sound.fadeIn = clip.sound.fadeOut = kSecond;
    CHECK_EQ(0.0f, gainAt(clip, 0));
    CHECK_EQ(0.5f, gainAt(clip, kSecond / 2));
    CHECK_EQ(1.0f, gainAt(clip, 2 * kSecond));
    CHECK_EQ(0.0f, gainAt(clip, 4 * kSecond));
}

TEST(a_waveform_knows_what_is_loud_and_what_is_silent) {
    // 13 s of a tone at half the loudness: a whole piece, and one that ends in silence.
    samples::ToneReader tone(13 * kSecond);
    Waveform waveform;
    CHECK(!waveform.between(0, kSecond));
    waveform.pieces.resize(3);
    CHECK(!waveform.between(0, kSecond));
    for (size_t i = 0; i < 2; i++) waveform.pieces[i] = std::make_shared<const Waveform::Piece>(*waveformPiece(tone, Progress()));
    const auto loud = waveform.between(9 * kSecond, 12 * kSecond);
    CHECK(std::fabs(loud->peak - 0.5f) < 0.01f);
    CHECK(std::fabs(loud->level - 0.5f / std::numbers::sqrt2_v<float>) < 0.01f);
    CHECK_EQ(0.0f, waveform.between(14 * kSecond, 15 * kSecond)->peak);
    CHECK(!waveform.between(25 * kSecond, 26 * kSecond));
    CHECK(waveform.between(5 * kSecond, 5 * kSecond).has_value());  // zoomed in, a bar is shorter than a point
    CHECK(!waveform.between(90 * kSecond, 91 * kSecond));
}

TEST(a_piece_of_a_waveform_that_failed_is_no_silence) {
    std::atomic<int> breaks = 1;
    samples::ToneReader tone(13 * kSecond, 0, &breaks);
    CHECK(!waveformPiece(tone, Progress()));
}

TEST(loudness_leaves_out_the_silence) {
    // A tone at half the loudness, and twice as long nothing.
    samples::ToneReader tone(2 * kSecond);
    Progress progress;
    const audio::Loudness loudness = audio::loudnessOf(tone, kSecond, 3 * kSecond, progress);
    CHECK(std::abs(progress.fraction() - 0.5f) < 0.01f);  // the tone ends half way
    CHECK(std::abs(loudness.level - 0.5f / std::numbers::sqrt2_v<float>) < 0.01f);
    CHECK(std::abs(loudness.peak - 0.5f) < 0.01f);
}

namespace {

// A drum machine: the bass on the first and third beat, a snare of noise on the others, soft hats between, and a chord over it.
Rhythm rhythmOf(double tempo, double seconds, double begins = 0, bool drums = true) {
    RhythmFinder finder;
    const double beat = 60 / tempo;
    uint32_t random = 1;
    std::vector<float> samples;
    for (int64_t i = 0; i < static_cast<int64_t>(seconds * media::kSampleRate); i++) {
        const double t = static_cast<double>(i) / media::kSampleRate, turn = 2 * std::numbers::pi;
        random = random * 1664525 + 1013904223;
        const double noise = static_cast<double>(random >> 16) / 32768 - 1;
        double sound = 0.05 * (std::sin(turn * 220 * t) + std::sin(turn * 277 * t));
        if (drums && t >= begins) {
            const double at = (t - begins) / beat, since = (at - std::floor(at)) * beat, half = std::fmod(at + 0.5, 1.0) * beat;
            const int number = static_cast<int>(at) % 4;
            if (number % 2 == 0) sound += (number == 0 ? 0.8 : 0.5) * std::exp(-since * 25) * std::sin(turn * 60 * since);
            else sound += 0.3 * std::exp(-since * 30) * noise;
            sound += 0.05 * std::exp(-half * 90) * noise;
        }
        samples.insert(samples.end(), 2, static_cast<float>(sound));
    }
    finder.hear(samples.data(), samples.size() / 2);
    return finder.found();
}

}  // namespace

TEST(the_beat_of_music_is_found_at_any_tempo) {
    for (const double tempo : {74.0, 97.0, 120.0, 128.0, 150.0}) {
        const Rhythm rhythm = rhythmOf(tempo, 24, 0.37);
        CHECK(std::fabs(rhythm.tempo - tempo) < 1);
        size_t right = 0;
        for (const Micros beat : rhythm.beats) {
            const double at = (toSeconds(beat) - 0.37) * tempo / 60;
            right += std::fabs(at - std::round(at)) * 60 / tempo < 0.03;
        }
        CHECK(right + 2 >= rhythm.beats.size() && rhythm.beats.size() + 3 >= static_cast<size_t>(23.6 * tempo / 60));
        // A bar begins with the heavy drum.
        const std::vector<Micros> bars = momentsOf(rhythm, RhythmStep::EveryBar);
        const double bar = (toSeconds(bars[1]) - 0.37) * tempo / 240;
        CHECK(std::fabs(bar - std::round(bar)) < 0.05);
        CHECK(momentsOf(rhythm, RhythmStep::EverySecond).size() * 2 <= rhythm.beats.size() + 1);
    }
}

TEST(no_beat_is_made_up) {
    const Rhythm rhythm = rhythmOf(120, 12, 0, false);
    CHECK(rhythm.tempo == 0 && rhythm.beats.empty() && rhythm.hits.size() <= 1);
    CHECK(RhythmFinder().found().hits.empty());
}

TEST(a_group_sounds_like_what_is_in_it_as_loud_as_it_is) {
    timeline::Project project;
    const auto song = edit::addMedia(project, edit::addAsset(project, samples::music(4 * kSecond)), kSecond);
    timeline::ClipId group = timeline::ClipId::None;
    CHECK(edit::makeGroup(project, {song}, "Music", &group).ok());
    CHECK(project.trackOf(group)->kind == timeline::TrackKind::Audio);
    project.clip(group)->sound.volume = 0.5f;
    edit::trimStart(project, group, 2 * kSecond);
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> second(media::kSampleRate * 2);
    mixer.mix(project, kSecond, second.data(), media::kSampleRate);
    CHECK_EQ(0.0f, loudest(second, 0, second.size()));  // cut off
    mixer.mix(project, 2 * kSecond, second.data(), media::kSampleRate);
    CHECK(std::fabs(loudest(second, 48000, 96000) - 0.25f) < 0.01f);
    mixer.mix(project, 5 * kSecond, second.data(), media::kSampleRate);
    CHECK_EQ(0.0f, loudest(second, 0, second.size()));
    project.clip(group)->sound.muted = true;
    mixer.mix(project, 2 * kSecond, second.data(), media::kSampleRate);
    CHECK_EQ(0.0f, loudest(second, 0, second.size()));
}

namespace {

// The largest step from one sample to the next, which is what clicks.
float steepest(const std::vector<float>& sound) {
    float most = 0;
    for (size_t i = 2; i < sound.size(); i++) most = std::max(most, std::fabs(sound[i] - sound[i - 2]));
    return most;
}

// A loudspeaker that asks when the test says so.
class HandSpeaker final : public engine::AudioOutput {
public:
    bool start(Fill fill) override {
        const std::lock_guard lock(mutex_);
        fill_ = std::move(fill);
        return true;
    }
    void stop() override {
        const std::lock_guard lock(mutex_);
        fill_ = nullptr;
    }
    Micros latency() const override { return 0; }
    bool isOpen() {
        const std::lock_guard lock(mutex_);
        return fill_ != nullptr;
    }
    void ask(std::vector<float>& heard, size_t frames) {
        const std::lock_guard lock(mutex_);
        std::vector<float> block(frames * 2);
        if (fill_) fill_(block.data(), frames);
        heard.insert(heard.end(), block.begin(), block.end());
    }

private:
    std::mutex mutex_;
    Fill fill_;
};

}  // namespace

TEST(blocks_follow_each_other_without_a_gap) {
    timeline::Project project;
    const auto song = edit::addMedia(project, edit::addAsset(project, samples::music(8 * kSecond)), 0);
    timeline::Project grouped = project;
    CHECK(edit::makeGroup(grouped, {song}, "Music", nullptr).ok());
    for (const timeline::Project* each : {&project, &grouped}) {
        for (const size_t length : {size_t{1024}, size_t{1000}, size_t{441}}) {
            samples::FakeLibrary library;
            Mixer mixer(library);
            std::vector<float> all, block(length * 2);
            for (int64_t i = 0; i < 100; i++) {
                mixer.mix(*each, media::samplesToTime(i * static_cast<int64_t>(length)), block.data(), length);
                all.insert(all.end(), block.begin(), block.end());
            }
            CHECK(steepest(all) < 0.03f);
            CHECK_EQ(1, library.opened);
        }
    }
}

TEST(a_split_is_not_heard) {
    timeline::Project project;
    const auto song = edit::addMedia(project, edit::addAsset(project, samples::music(4 * kSecond)), 0);
    timeline::Project whole = project;
    CHECK(edit::split(project, song, kSecond + 12'345).ok());
    samples::FakeLibrary library, other;
    Mixer mixer(library), plain(other);
    std::vector<float> all, expected, block(1024 * 2);
    for (int i = 0; i < 90; i++) {
        mixer.mix(project, media::samplesToTime(i * 1024), block.data(), 1024);
        all.insert(all.end(), block.begin(), block.end());
        plain.mix(whole, media::samplesToTime(i * 1024), block.data(), 1024);
        expected.insert(expected.end(), block.begin(), block.end());
    }
    float most = 0;
    for (size_t i = 0; i < all.size(); i++) most = std::max(most, std::fabs(all[i] - expected[i]));
    CHECK(most < 0.001f);
    CHECK(steepest(all) < 0.04f);
    CHECK_EQ(1, library.opened);
}

TEST(the_file_of_the_next_clip_is_open_before_its_cut) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(kSecond)), 2 * kSecond);
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> block(1024 * 2);
    mixer.mix(project, 0, block.data(), 1024);
    CHECK_EQ(0, library.opened);
    for (int i = 60; i < 110; i++) {
        mixer.mix(project, media::samplesToTime(i * 1024), block.data(), 1024);
        CHECK_EQ(1, library.opened);
    }
}

TEST(what_one_file_plays_is_left_as_it_is) {
    std::vector<float> loud(2000);
    for (size_t i = 0; i < loud.size(); i++) loud[i] = 0.99f * std::sin(static_cast<float>(i) * 0.05f);
    const std::vector<float> before = loud;
    Limiter limiter;
    limiter.apply(loud.data(), loud.size() / 2);
    CHECK(loud == before);
}

TEST(playing_never_clicks) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(20 * kSecond)), 0);
    samples::FakeLibrary library;
    HandSpeaker speaker;
    engine::Player player(library, speaker);
    player.setProject(std::make_shared<timeline::Project>(project));
    std::vector<float> heard;
    const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(10)); };
    for (int turn = 0; turn < 3; turn++) {
        player.play(kSecond * turn + 777);
        for (int i = 0; i < 100 && !speaker.isOpen(); i++) wait();
        wait();
        for (int i = 0; i < 20; i++) {
            speaker.ask(heard, 960);
            if (i % 2 == 0) wait();
        }
        for (int i = 0; i < 40; i++) speaker.ask(heard, 960);  // faster than anybody can mix
        wait();
        for (int i = 0; i < 5; i++) speaker.ask(heard, 960);
        player.pause();
        for (int i = 0; i < 3; i++) speaker.ask(heard, 960);
        CHECK_EQ(0.0f, heard.back());
    }
    CHECK(loudest(heard, 0, heard.size()) > 0.4f);
    CHECK(steepest(heard) < 0.06f);  // of the tone itself 0.03
    for (int i = 0; i < 400 && speaker.isOpen(); i++) wait();
    CHECK(!speaker.isOpen());
}

TEST(time_never_goes_back_while_it_plays) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(20 * kSecond)), 0);
    samples::FakeLibrary library;
    HandSpeaker speaker;
    engine::Player player(library, speaker);
    player.setProject(std::make_shared<timeline::Project>(project));
    player.play(kSecond);
    for (int i = 0; i < 100 && !speaker.isOpen(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    std::vector<float> heard;
    const auto begin = std::chrono::steady_clock::now();
    const auto gone = [&] { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - begin).count(); };
    Micros before = 0, longest = 0, asked = 0;
    while (gone() < kSecond) {
        // Phones ask for several buffers at once, and then for none.
        while (asked < gone()) {
            for (int i = 0; i < 4; i++) speaker.ask(heard, 1024);
            asked += media::samplesToTime(4 * 1024);
        }
        const Micros now = player.position();
        CHECK(now >= before);
        if (before > 0) longest = std::max(longest, now - before);
        before = now;
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    CHECK(longest < kSecond / 10);
    CHECK(std::llabs(before - 2 * kSecond) < kSecond / 5);
    // A pause and another start may go anywhere.
    player.pause();
    player.play(0);
    CHECK(player.position() < kSecond / 2);
}

namespace {

void waitUntil(const std::function<bool()>& there) {
    for (int i = 0; i < 1000 && !there(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(there());
}

// As a loudspeaker does: a block each time the last one is over.
std::vector<float> hearFor(HandSpeaker& speaker, Micros length) {
    std::vector<float> heard;
    const auto begin = std::chrono::steady_clock::now();
    for (int64_t i = 0; media::samplesToTime(i * 1024) < length; i++) {
        std::this_thread::sleep_until(begin + std::chrono::microseconds(media::samplesToTime(i * 1024)));
        speaker.ask(heard, 1024);
    }
    return heard;
}

}  // namespace

TEST(sound_that_was_prepared_begins_at_once_and_a_busy_phone_does_not_break_it) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(20 * kSecond)), 0);
    samples::FakeLibrary library;
    library.soundStallMs = 200;
    HandSpeaker speaker;
    engine::Player player(library, speaker);
    player.setProject(std::make_shared<timeline::Project>(project));
    for (const Micros from : {Micros{0}, 7 * kSecond, 3 * kSecond}) {
        player.prepare(from);
        waitUntil([&] { return player.isReady(); });
        std::vector<float> before;
        speaker.ask(before, 1024);
        CHECK_EQ(0.0f, loudest(before, 0, before.size()));
        CHECK_EQ(from, player.position());
        player.play(from);
        const std::vector<float> heard = hearFor(speaker, kSecond * 3 / 2);
        CHECK(loudest(heard, 0, 1024) > 0.4f);
        CHECK(steepest(heard) < 0.06f);
        CHECK_EQ(0, player.health().gaps);
        CHECK(player.health().ahead > 0);
        player.pause();
    }
    CHECK_EQ(1, library.opened);  // another place in the file is no reason to open it again
}

TEST(a_sound_decoder_that_was_taken_away_is_replaced) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(4 * kSecond)), 0);
    samples::FakeLibrary library;
    Mixer mixer(library);
    std::vector<float> block(1024 * 2);
    const auto mix = [&](int64_t i) { mixer.mix(project, media::samplesToTime(i * 1024), block.data(), 1024); };
    mix(0);
    library.soundBreaks = 1;
    mix(1);
    mix(2);
    CHECK_EQ(2, library.opened);
    CHECK(loudest(block, 0, block.size()) > 0.4f);
    // One that always fails is not opened with every block.
    library.soundBreaks = 1000;
    for (int64_t i = 3; i < 40; i++) mix(i);
    CHECK(library.opened <= 3);
}

namespace {

// Has much sound ahead, as that of a phone: it plays from a queue, and asks for more whenever there is room.
class DeepSpeaker final : public engine::AudioOutput {
public:
    ~DeepSpeaker() override { stop(); }
    bool start(Fill fill) override {
        ends_ = false;
        thread_ = std::thread([this, fill = std::move(fill)] {
            std::vector<float> block(512 * 2);
            auto drained = std::chrono::steady_clock::now();
            while (!ends_) {
                const auto now = std::chrono::steady_clock::now();
                if (queue_ > std::chrono::milliseconds(300) + now - drained) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    continue;
                }
                const size_t count = fill(block.data(), 512);
                if (count == 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    continue;
                }
                if (queue_.count() == 0) drained = now;
                if (queue_.count() > 0 && now - drained > queue_) gaps_++;
                queue_ += std::chrono::microseconds(media::samplesToTime(512));
                const std::lock_guard lock(mutex_);
                heard.insert(heard.end(), block.begin(), block.end());
            }
        });
        return true;
    }
    void stop() override {
        ends_ = true;
        if (thread_.joinable()) thread_.join();
        queue_ = {};
    }
    Micros latency() const override { return 0; }
    bool isDeep() const override { return true; }
    int gaps() const override { return gaps_; }
    std::vector<float> takeHeard() {
        const std::lock_guard lock(mutex_);
        return std::exchange(heard, {});
    }

private:
    std::chrono::steady_clock::duration queue_{};
    std::atomic<bool> ends_{true};
    std::atomic<int> gaps_{0};
    std::mutex mutex_;
    std::vector<float> heard;
    std::thread thread_;
};

}  // namespace

TEST(a_phone_with_many_programs_plays_without_a_gap) {
    timeline::Project project;
    edit::addMedia(project, edit::addAsset(project, samples::music(30 * kSecond)), 0);
    samples::FakeLibrary library;
    library.soundStallMs = 450;  // of each half second
    DeepSpeaker speaker;
    engine::Player player(library, speaker);
    player.setProject(std::make_shared<timeline::Project>(project));
    for (const Micros from : {Micros{0}, 9 * kSecond, 4 * kSecond}) {
        player.prepare(from);
        waitUntil([&] { return player.isReady(); });
        CHECK(speaker.takeHeard().empty());
        player.play(from);
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        CHECK_EQ(0, player.health().gaps);
        player.pause();
        const std::vector<float> heard = speaker.takeHeard();
        CHECK(heard.size() > media::kSampleRate * 2);
        CHECK(steepest(heard) < 0.06f);
    }
    // Paused and played again at once: nothing of before is heard.
    player.play(kSecond);
    player.pause();
    player.play(2 * kSecond);
    waitUntil([&] { return player.position() > 2 * kSecond; });
}
