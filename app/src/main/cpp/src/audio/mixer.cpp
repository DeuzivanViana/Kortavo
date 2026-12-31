#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace kortavo::audio {
namespace {

using timeline::Clip;

constexpr size_t kGainStep = 64;              // frames between two looks at the volume
constexpr Micros kNoSeek = kSecond / 500;     // rounding, not a jump
constexpr Micros kDeclick = kSecond / 200;    // cuts fade for 5 ms, or they would click
constexpr Micros kAhead = kSecond;            // files of clips that begin within this are opened
constexpr Micros kListensBack = kSecond * 3 / 2;  // before a jump, to know whether somebody is speaking
constexpr size_t kListensAtOnce = 4800;
constexpr float kTurnDown = 1.0f / 96, kTurnUp = 1.0f / (media::kSampleRate / 4);  // of the limiter, for each frame

// The end of a block is a fraction of a microsecond off. Rounded down, its last sample would be missing, which clicks.
int64_t nearestSample(Micros time) { return media::timeToSamples(time + media::samplesToTime(1) / 2); }

float ramp(Micros time, Micros length) {
    return length <= 0 ? 1.0f : std::clamp(static_cast<float>(static_cast<double>(time) / static_cast<double>(length)), 0.0f, 1.0f);
}

float gainAt(const Clip& clip, Micros local, Micros shortestIn, Micros shortestOut) {
    const float in = ramp(local, std::max(clip.sound.fadeIn, shortestIn)), out = ramp(clip.duration - local, std::max(clip.sound.fadeOut, shortestOut));
    return std::max(0.0f, clip.sound.volume.at(local)) * in * out;
}

// `next` plays on in the file where `clip` ends.
bool goesOn(const timeline::Project& project, const Clip& clip, const Clip& next) {
    const auto *from = clip.as<timeline::MediaContent>(), *to = next.as<timeline::MediaContent>();
    if (from == nullptr || to == nullptr || from->asset != to->asset || from->speed != to->speed || from->curve != to->curve || from->keepPitch != to->keepPitch) return false;
    if (clip.sound.care != next.sound.care || clip.sound.duck != next.sound.duck) return false;
    if (clip.end() != next.start || clip.sound.fadeOut > 0 || next.sound.fadeIn > 0) return false;
    return timeline::makesSound(project, clip) && timeline::makesSound(project, next) && std::llabs(timeline::sourceTimeAt(*from, clip.duration) - to->sourceStart) <= kNoSeek;
}

bool anyMakesRoom(const std::vector<timeline::Track>& tracks) {
    bool any = false;
    timeline::forEachClip(tracks, [&any](const Clip& clip) { any |= clip.sound.duck > 0; });
    return any;
}

// Goes to a place in a file with the cleaner in the middle of its work, so that nobody hears it find out what the noise is.
void goTo(media::AudioReader& reader, VoiceCleaner& cleaner, Micros time) {
    std::vector<float> samples(static_cast<size_t>(media::timeToSamples(VoiceCleaner::kLearning)) * 2);
    const Micros before = std::clamp<Micros>(time, 0, VoiceCleaner::kLearning);
    if (before < VoiceCleaner::kLearning) {
        reader.seek(0);
        cleaner.learn(samples.data(), reader.read(samples.data(), samples.size() / 2));
    }
    reader.seek(time - before);
    cleaner.read([&reader](float* out, size_t wanted) { return reader.read(out, wanted); }, samples.data(), static_cast<size_t>(media::timeToSamples(before)));
}

// Follows the speeds of a clip from `local` on.
TimeStretcher stretcherFor(const timeline::MediaContent& media, Micros local) {
    if (media.curve.empty()) return {media.speed, media.keepPitch};
    constexpr double kEach = static_cast<double>(kSecond) / media::kSampleRate;
    const auto from = static_cast<double>(local);
    const double place = timeline::sourcePlaceAt(media, from);
    return {[media, from, place](double frames) { return (timeline::sourcePlaceAt(media, from + frames * kEach) - place) / kEach; }, media.keepPitch};
}

}  // namespace

float gainAt(const Clip& clip, Micros local) { return gainAt(clip, local, kDeclick, kDeclick); }

void Limiter::apply(float* samples, size_t frames) {
    bool isLoud = gain_ < 1;
    gains_.resize(frames);
    for (size_t i = 0; i < frames; i++) {
        const float peak = std::max(std::fabs(samples[i * 2]), std::fabs(samples[i * 2 + 1]));
        gains_[i] = peak > 1 ? 1 / peak : 1.0f;
        isLoud |= peak > 1;
    }
    if (!isLoud) return;
    // Down before a peak, and slowly up after it.
    for (size_t i = frames; i-- > 1;) gains_[i - 1] = std::min(gains_[i - 1], gains_[i] + kTurnDown);
    for (size_t i = 0; i < frames; i++) {
        gain_ = std::min(gains_[i], gain_ + kTurnUp);
        samples[i * 2] *= gain_;
        samples[i * 2 + 1] *= gain_;
    }
}

void Mixer::mix(const timeline::Project& project, Micros time, float* samples, size_t frames) {
    std::fill(samples, samples + frames * 2, 0.0f);
    for (auto& [id, voice] : voices_) voice.used = false;
    mayPrepare_ = true;
    const Span heard{time, time + media::samplesToTime(static_cast<int64_t>(frames))};
    if (anyMakesRoom(project.tracks)) {
        mixWithRoom(project, time, heard, samples, frames);
    } else {
        duckerNext_ = -1;
        mixTracks(project, project.tracks, time, heard, nullptr, samples, frames);
    }
    std::erase_if(voices_, [](const auto& entry) { return !entry.second.used; });
    limiter_.apply(samples, frames);
}

void Mixer::mixWithRoom(const timeline::Project& project, Micros time, Span heard, float* samples, size_t frames) {
    if (duckerNext_ < 0 || std::llabs(duckerNext_ - time) > kNoSeek) {
        ducker_ = {};
        const bool mayPrepare = std::exchange(mayPrepare_, false);
        const Micros from = std::max<Micros>(0, time - kListensBack);
        const int64_t total = nearestSample(time - from);
        std::vector<float> before;
        for (int64_t at = 0; at < total;) {
            const auto count = static_cast<size_t>(std::min<int64_t>(total - at, kListensAtOnce));
            const Micros now = from + media::samplesToTime(at);
            before.assign(count * 2, 0.0f);
            speech_.resize(count);
            mixTracks(project, project.tracks, now, {now, now + media::samplesToTime(static_cast<int64_t>(count))}, nullptr, before.data(), count);
            ducker_.hear(before.data(), count, speech_.data());
            at += static_cast<int64_t>(count);
        }
        mayPrepare_ = mayPrepare;
        for (auto& [id, voice] : voices_) voice.used = false;
    }
    mixTracks(project, project.tracks, time, heard, nullptr, samples, frames);
    speech_.resize(frames);
    ducker_.hear(samples, frames, speech_.data());
    makesRoom_ = true;
    mixTracks(project, project.tracks, time, heard, nullptr, samples, frames);
    makesRoom_ = false;
    duckerNext_ = heard.to;
}

Micros Mixer::Around::outside(Micros inside) const { return inside - group.as<timeline::GroupContent>()->start + group.start; }

float Mixer::Around::gainAt(Micros inside) const {
    const Micros at = outside(inside);
    return audio::gainAt(group, at - group.start) * (next == nullptr ? 1.0f : next->gainAt(at));
}

float Mixer::Around::duck() const { return std::max(group.sound.duck, next == nullptr ? 0.0f : next->duck()); }

void Mixer::mixTracks(const timeline::Project& project, const std::vector<timeline::Track>& tracks, Micros time, Span heard, const Around* around, float* samples, size_t frames) {
    for (const timeline::Track& track : tracks) {
        if (track.muted) continue;
        for (size_t i = 0; i < track.clips.size(); i++) {
            const Clip& clip = track.clips[i];
            const Span part{std::max(heard.from, clip.start), std::min(heard.to, clip.end())};
            const bool isSoon = clip.start >= heard.to && clip.start < heard.to + kAhead;
            if ((part.from >= part.to && !isSoon) || !timeline::makesSound(project, clip)) continue;
            const bool isGroup = clip.as<timeline::GroupContent>() != nullptr;
            if (!isGroup && makesRoom_ != (std::max(clip.sound.duck, around == nullptr ? 0.0f : around->duck()) > 0)) continue;
            Joins joins;
            if (i > 0 && goesOn(project, track.clips[i - 1], clip)) joins.before = &track.clips[i - 1];
            joins.after = i + 1 < track.clips.size() && goesOn(project, clip, track.clips[i + 1]);
            if (isSoon) {
                if (joins.before == nullptr) prepare(project, clip);
                continue;
            }
            if (const auto* group = clip.as<timeline::GroupContent>()) {
                const Around now{clip, around};
                const Micros shift = group->start - clip.start;
                mixTracks(project, group->tracks, time + shift, {part.from + shift, part.to + shift}, &now, samples, frames);
            } else {
                add(project, clip, joins, time, part, around, samples, frames);
            }
        }
    }
}

Mixer::Voice& Mixer::voiceFor(const timeline::Project& project, const Clip& clip, const Clip* before, Micros time) {
    const timeline::MediaContent& media = *clip.as<timeline::MediaContent>();
    const timeline::VoiceCare& care = clip.sound.care;
    const auto found = voices_.find(clip.id);
    std::unique_ptr<media::AudioReader> reader;
    bool renewed = false;
    if (found != voices_.end()) {
        Voice& voice = found->second;
        const bool failed = voice.reader && voice.reader->failed(), follows = std::llabs(voice.next - time) <= kNoSeek;
        renewed = failed && follows;
        if (voice.media == media && voice.start == clip.start && follows && (!failed || voice.renewed) && (voice.cleaner != nullptr) == care.isOn()) {
            if (voice.cleaner) voice.cleaner->set(care);
            return voice;
        }
        // Opening a file takes a phone longer than going to another place in it.
        if (voice.media.asset == media.asset && !failed) reader = std::move(voice.reader);
        voices_.erase(found);
    }
    if (const auto last = before == nullptr ? voices_.end() : voices_.find(before->id); last != voices_.end() && std::llabs(last->second.next - time) <= kNoSeek && time - clip.start <= kNoSeek) {
        auto taken = voices_.extract(last);
        taken.key() = clip.id;
        taken.mapped().media = media;
        taken.mapped().start = clip.start;
        return voices_.insert(std::move(taken)).position->second;
    }
    if (!reader) reader = library_.openAudio(project.asset(media.asset)->path);
    Voice voice{std::move(reader), stretcherFor(media, time - clip.start), care.isOn() ? std::make_unique<VoiceCleaner>(care) : nullptr, media, clip.start, time, true, renewed};
    if (voice.reader) {
        const Micros at = timeline::sourceTimeAt(media, time - clip.start);
        if (voice.cleaner) goTo(*voice.reader, *voice.cleaner, at);
        else voice.reader->seek(at);
    }
    return voices_.emplace(clip.id, std::move(voice)).first->second;
}

void Mixer::prepare(const timeline::Project& project, const Clip& clip) {
    if (clip.as<timeline::MediaContent>() == nullptr) return;
    if (const auto found = voices_.find(clip.id); found != voices_.end()) {
        found->second.used = true;
        return;
    }
    if (!std::exchange(mayPrepare_, false)) return;
    voiceFor(project, clip, nullptr, clip.start).used = true;
}

void Mixer::add(const timeline::Project& project, const Clip& clip, const Joins& joins, Micros time, Span heard, const Around* around, float* samples, size_t frames) {
    // The clip may begin or end inside of this block.
    const auto skip = static_cast<size_t>(std::max<int64_t>(0, nearestSample(heard.from - time)));
    const size_t end = std::min(frames, static_cast<size_t>(std::max<int64_t>(0, nearestSample(heard.to - time))));
    if (skip >= end) return;
    const size_t count = end - skip;
    const Micros from = std::max(time, heard.from);
    Voice& voice = voiceFor(project, clip, joins.before, from);
    voice.used = true;
    voice.next = from + media::samplesToTime(static_cast<int64_t>(count));
    if (!voice.reader) return;

    scratch_.resize(count * 2);
    const auto file = [&voice](float* out, size_t wanted) { return voice.reader->read(out, wanted); };
    voice.stretcher.read([&](float* out, size_t wanted) { return voice.cleaner ? voice.cleaner->read(file, out, wanted) : file(out, wanted); }, scratch_.data(), count);
    if (makesRoom_) {
        const float duck = std::max(clip.sound.duck, around == nullptr ? 0.0f : around->duck());
        for (size_t i = 0; i < count; i++) {
            const float room = 1 - duck * speech_[skip + i];
            scratch_[i * 2] *= room;
            scratch_[i * 2 + 1] *= room;
        }
    }
    float* out = samples + skip * 2;
    const auto gainOf = [&](Micros at) { return gainAt(clip, at - clip.start, joins.before != nullptr ? 0 : kDeclick, joins.after ? 0 : kDeclick) * (around == nullptr ? 1.0f : around->gainAt(at)); };
    float gain = gainOf(from);
    for (size_t at = 0; at < count; at += kGainStep) {
        const size_t step = std::min(kGainStep, count - at);
        const float next = gainOf(from + media::samplesToTime(static_cast<int64_t>(at + step)));
        for (size_t i = 0; i < step; i++) {
            const float now = gain + (next - gain) * static_cast<float>(i) / static_cast<float>(step);
            out[(at + i) * 2] += scratch_[(at + i) * 2] * now;
            out[(at + i) * 2 + 1] += scratch_[(at + i) * 2 + 1] * now;
        }
        gain = next;
    }
}

void reverse(float* samples, size_t frames) {
    for (size_t i = 0, j = frames; i + 1 < j; i++) {
        j--;
        std::swap_ranges(samples + i * 2, samples + i * 2 + 2, samples + j * 2);
    }
}

}  // namespace kortavo::audio
