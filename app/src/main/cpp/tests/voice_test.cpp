#include <cmath>
#include <functional>
#include <numbers>

#include "audio/mixer.h"
#include "check.h"
#include "samples.h"
#include "storage/project_json.h"

using namespace kortavo;
using namespace kortavo::audio;

namespace {

using Sound = std::function<float(double seconds)>;

// The same noise wherever one begins to read.
float hiss(int64_t at) {
    auto x = static_cast<uint64_t>(at) * 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return static_cast<float>((x ^ (x >> 31)) >> 40) / static_cast<float>(1 << 23) - 1;
}
float hissAt(double t) { return hiss(std::llround(t * media::kSampleRate)); }

// Syllables of a fifth of a second with short gaps, for 2 s, and then a pause of 2 s.
float speechAt(double t) {
    if (std::fmod(t, 4) >= 2 || std::fmod(t, 0.3) >= 0.2) return 0;
    float sum = 0;
    for (const double pitch : {150.0, 300.0, 600.0, 1200.0, 2400.0}) sum += static_cast<float>(std::sin(2 * std::numbers::pi * pitch * t));
    return sum * 0.08f * static_cast<float>(std::sin(std::numbers::pi * std::fmod(t, 0.3) / 0.2));
}

class SoundReader final : public media::AudioReader {
public:
    SoundReader(Sound sound, Micros length) : sound_(std::move(sound)), end_(media::timeToSamples(length)) {}
    void seek(Micros time) override { at_ = media::timeToSamples(time); }
    size_t read(float* samples, size_t frames) override {
        size_t done = 0;
        for (; done < frames && at_ < end_; done++, at_++) samples[done * 2] = samples[done * 2 + 1] = sound_(static_cast<double>(at_) / media::kSampleRate);
        return done;
    }

private:
    Sound sound_;
    int64_t at_ = 0, end_;
};

constexpr Micros kLength = 12 * kSecond;
constexpr float kBarely = 0.001f;  // takes the rumble out and no noise

class SoundLibrary final : public media::MediaLibrary {
public:
    std::map<std::string, Sound> sounds;
    Status probe(const std::string&, timeline::Asset&) override { return Status::success(); }
    std::unique_ptr<media::VideoReader> openVideo(const std::string&) override { return nullptr; }
    std::unique_ptr<media::AudioReader> openAudio(const std::string& path) override { return std::make_unique<SoundReader>(sounds.at(path), kLength); }
    media::FramePtr loadImage(const std::string&) override { return nullptr; }
    media::FramePtr decodeImage(std::string_view, int) override { return nullptr; }
};

struct Movie {
    timeline::Project project;
    SoundLibrary library;

    timeline::Sound& add(const std::string& name, Sound sound) {
        library.sounds[name] = std::move(sound);
        timeline::Asset asset = samples::music(kLength);
        asset.path = asset.name = name;
        return project.clip(edit::addMedia(project, edit::addAsset(project, asset), 0))->sound;
    }
    // The left channel.
    std::vector<float> heard(Micros from, Micros length, Mixer& mixer, size_t block = 1024) {
        std::vector<float> all, pairs(block * 2);
        const auto total = static_cast<size_t>(media::timeToSamples(length));
        for (size_t at = 0; at < total; at += block) {
            const size_t count = std::min(block, total - at);
            mixer.mix(project, from + media::samplesToTime(static_cast<int64_t>(at)), pairs.data(), count);
            for (size_t i = 0; i < count; i++) all.push_back(pairs[i * 2]);
        }
        return all;
    }
    std::vector<float> heard(Micros from, Micros length) {
        Mixer mixer(library);
        return heard(from, length, mixer);
    }
};

float loudness(const std::vector<float>& samples, double from, double to) {
    double power = 0;
    const auto first = static_cast<size_t>(from * media::kSampleRate), last = static_cast<size_t>(to * media::kSampleRate);
    for (size_t i = first; i < last; i++) power += samples[i] * samples[i];
    return static_cast<float>(10 * std::log10(power / static_cast<double>(last - first) + 1e-12));
}

float likeness(const std::vector<float>& a, const std::vector<float>& b, size_t from) {
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = from; i < a.size(); i++) {
        ab += a[i] * b[i];
        aa += a[i] * a[i];
        bb += b[i] * b[i];
    }
    return static_cast<float>(ab / std::sqrt(aa * bb));
}

float tone(double t, double pitch, float loud) { return loud * static_cast<float>(std::sin(2 * std::numbers::pi * pitch * t)); }

float changeOf(double pitch, const timeline::VoiceCare& care, float loud = 0.05f) {
    Movie movie;
    movie.add("tone", [=](double t) { return tone(t, pitch, loud); }).care = care;
    const std::vector<float> after = movie.heard(2 * kSecond, kSecond);
    return loudness(after, 0, 1) - 20 * std::log10(loud / std::numbers::sqrt2_v<float>);
}

}  // namespace

TEST(noise_goes_and_the_voice_stays_in_its_place) {
    Movie noisy, clean;
    noisy.add("noisy", [](double t) { return speechAt(t) + 0.03f * hissAt(t); }).care.noise = 0.8f;
    clean.add("clean", speechAt).care.noise = kBarely;
    for (const Micros from : {Micros{0}, 4 * kSecond}) {
        const std::vector<float> after = noisy.heard(from, 4 * kSecond), wanted = clean.heard(from, 4 * kSecond);
        const float before = 20 * std::log10(0.03f / std::sqrt(3.0f));
        CHECK(loudness(after, 2.5, 3.9) < before - 18);  // in the pause
        CHECK(std::fabs(loudness(after, 0, 2) - loudness(wanted, 0, 2)) < 1);
        CHECK(likeness(after, wanted, 0) > 0.98f);  // not late, too
    }
}

TEST(a_voice_without_noise_is_left_alone) {
    Movie movie, same;
    movie.add("voice", speechAt).care.noise = 1;
    same.add("voice", speechAt).care.noise = kBarely;
    CHECK(likeness(movie.heard(0, 4 * kSecond), same.heard(0, 4 * kSecond), 0) > 0.98f);
}

TEST(a_cleaned_sound_is_heard_to_its_end) {
    Movie movie;
    movie.add("tone", [](double t) { return tone(t, 1000, 0.3f); }).care.treble = 0.1f;
    const std::vector<float> end = movie.heard(kLength - kSecond, kSecond);
    CHECK(std::fabs(loudness(end, 0.9, 0.99) - loudness(end, 0.1, 0.5)) < 0.3f);
}

TEST(the_equalizer_changes_what_it_says) {
    CHECK(std::fabs(changeOf(60, {.bass = 12}) - 12) < 1.5f);
    CHECK(std::fabs(changeOf(2500, {.middle = -9}) + 9) < 0.5f);
    CHECK(std::fabs(changeOf(15000, {.treble = 6}) - 6) < 1);
    CHECK(std::fabs(changeOf(1000, {.bass = 6, .treble = 6})) < 0.7f);
}

TEST(the_compressor_brings_loud_and_quiet_together) {
    const float quiet = changeOf(1000, {.even = 0.8f}, 0.03f), loud = changeOf(1000, {.even = 0.8f}, 0.8f);
    CHECK(quiet > 5);
    CHECK(loud < quiet - 10);
}

TEST(music_makes_room_while_somebody_speaks) {
    Movie movie;
    movie.add("voice", speechAt);
    movie.add("music", [](double t) { return tone(t, 9000, 0.2f); }).duck = 0.8f;
    // The voice has nothing up there.
    const auto musicOnly = [](const std::vector<float>& all, double from, double to) {
        double sine = 0, cosine = 0;
        const auto first = static_cast<size_t>(from * media::kSampleRate), last = static_cast<size_t>(to * media::kSampleRate);
        for (size_t i = first; i < last; i++) {
            const double turn = 2 * std::numbers::pi * 9000 * static_cast<double>(i) / media::kSampleRate;
            sine += all[i] * std::sin(turn);
            cosine += all[i] * std::cos(turn);
        }
        return 2 * std::hypot(sine, cosine) / static_cast<double>(last - first);
    };
    const std::vector<float> all = movie.heard(0, 8 * kSecond);
    CHECK(std::fabs(musicOnly(all, 0.8, 1.9) - 0.04) < 0.01);  // also between the syllables
    CHECK(std::fabs(musicOnly(all, 3.7, 3.95) - 0.2) < 0.01);
    CHECK(std::fabs(musicOnly(all, 4.8, 5.9) - 0.04) < 0.01);
    // Who begins in the middle of a word hears the same.
    CHECK(std::fabs(musicOnly(movie.heard(5 * kSecond, kSecond / 2), 0, 0.5) - 0.04) < 0.01);
    // Backwards, as an export does it: each block is a jump.
    Mixer mixer(movie.library);
    movie.heard(5 * kSecond + kSecond / 2, kSecond / 2, mixer, 24000);
    CHECK(std::fabs(musicOnly(movie.heard(5 * kSecond, kSecond / 2, mixer, 24000), 0, 0.5) - 0.04) < 0.01);
}

TEST(music_does_not_make_room_for_a_steady_noise) {
    Movie movie;
    movie.add("fan", [](double t) { return 0.05f * hissAt(t); });
    movie.add("music", [](double t) { return tone(t, 1000, 0.2f); }).duck = 1;
    CHECK(std::fabs(loudness(movie.heard(6 * kSecond, kSecond), 0, 1) - 20 * std::log10(0.2f / std::numbers::sqrt2_v<float>)) < 0.3f);
}

TEST(a_split_of_a_cleaned_voice_is_not_heard) {
    Movie whole, cut;
    for (Movie* movie : {&whole, &cut}) {
        movie->add("voice", [](double t) { return speechAt(t) + 0.02f * hissAt(t); }).care = {0.6f, -2, 2, 1, 0.4f};
        movie->add("music", [](double t) { return tone(t, 500, 0.1f); }).duck = 0.5f;
    }
    std::vector<timeline::ClipId> ids;
    timeline::forEachClip(cut.project.tracks, [&](const timeline::Clip& clip) { ids.push_back(clip.id); });
    for (const timeline::ClipId id : ids) CHECK(edit::split(cut.project, id, kSecond).ok());
    CHECK(whole.heard(0, 2 * kSecond) == cut.heard(0, 2 * kSecond));
}

TEST(what_is_done_to_a_voice_is_saved) {
    Movie movie;
    timeline::Sound& sound = movie.add("voice", speechAt);
    sound.duck = 0.5f;
    sound.care = {0.5f, -3, 2, 1, 0.25f};
    timeline::Project read;
    CHECK(storage::fromJson(storage::toJson(movie.project), read).ok());
    CHECK(read == movie.project);
    sound.duck = 7;
    sound.care.bass = -500;
    CHECK(storage::fromJson(storage::toJson(movie.project), read).ok());
    timeline::forEachClip(read.tracks, [](const timeline::Clip& clip) { CHECK(clip.sound.duck == 1 && clip.sound.care.bass == -12); });
}
