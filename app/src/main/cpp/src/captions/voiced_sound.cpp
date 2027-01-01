#include "captions/voiced_sound.h"

#include <algorithm>

namespace kortavo::captions {
namespace {

constexpr size_t kLongestSilence = Speech::kRate;    // what Whisper bears before the first word
constexpr size_t kAir = Speech::kRate * 4 / 10;      // stays around a voice, which begins and ends softly
constexpr size_t kShortestPart = Speech::kRate / 2;  // more than such air: it holds a voice

Micros timeOfSample(size_t sample) { return static_cast<Micros>(sample) * kSecond / Speech::kRate; }

// The sound without what lies between voices far apart.
std::vector<Stretch> withoutSilences(size_t length, const std::vector<Stretch>& voices) {
    std::vector<Stretch> kept;
    size_t from = 0, spoken = 0;  // where the part that is kept begins, and how far the voices have come
    for (const Stretch voice : voices) {
        if (voice.from > spoken + kLongestSilence) {
            if (spoken > 0) kept.push_back({from, spoken + kAir - from});
            from = voice.from - kAir;
        }
        spoken = std::max(spoken, voice.from + voice.length);
    }
    kept.push_back({from, (length > spoken + kLongestSilence ? spoken + kAir : length) - from});
    return kept;
}

}  // namespace

VoicedSound::VoicedSound(const Speech& whole, const std::vector<Stretch>& voices) : whole_(whole) {
    const size_t length = whole.samples.size();
    const std::vector<Stretch> kept = voices.empty() ? std::vector<Stretch>{{0, length}} : withoutSilences(length, voices);
    size_t heard = 0;
    for (const Stretch part : kept) {
        pieces_.push_back({heard, part});
        heard += part.length;
    }
    if (heard == length) return;
    shortened_.emplace().samples.reserve(heard);
    for (const Stretch part : kept) {
        const auto from = whole.samples.begin() + static_cast<std::ptrdiff_t>(part.from);
        shortened_->samples.insert(shortened_->samples.end(), from, from + static_cast<std::ptrdiff_t>(part.length));
    }
}

std::vector<Stretch> VoicedSound::stretches(size_t longest) const {
    std::vector<Stretch> parts;
    size_t at = 0;
    for (const Stretch part : stretchesOf(whole_, longest)) {
        const size_t end = heardBefore(part.from + part.length);
        if (end < at + kShortestPart) continue;
        parts.push_back({at, end - at});
        at = end;
    }
    if (parts.empty()) parts.push_back({});
    parts.back().length = speech().samples.size() - parts.back().from;
    return parts;
}

const VoicedSound::Piece& VoicedSound::pieceAt(Micros heard) const {
    const auto after = std::upper_bound(pieces_.begin(), pieces_.end(), heard, [](Micros time, const Piece& piece) { return time < timeOfSample(piece.heard); });
    return after == pieces_.begin() ? *after : *std::prev(after);
}

// How much of what comes before a place in the whole sound is heard.
size_t VoicedSound::heardBefore(size_t said) const {
    size_t heard = 0;
    for (const Piece& piece : pieces_) {
        if (said > piece.said.from) heard = piece.heard + std::min(said - piece.said.from, piece.said.length);
    }
    return heard;
}

Micros VoicedSound::timeOf(Micros heard) const {
    if (heard >= speech().duration()) return whole_.duration();
    const Piece& piece = pieceAt(heard);
    return timeOfSample(piece.said.from) + heard - timeOfSample(piece.heard);
}

void VoicedSound::putBack(Cue& cue) const {
    // A word is said in one go: where most of it is, all of it is.
    const auto move = [this](Micros& start, Micros& end) {
        const Piece& piece = pieceAt((start + end) / 2);
        for (Micros* time : {&start, &end}) *time = timeOfSample(piece.said.from) + std::clamp<Micros>(*time - timeOfSample(piece.heard), 0, timeOfSample(piece.said.length));
    };
    if (cue.words.empty()) return move(cue.start, cue.end);
    const Micros before = cue.start;
    for (timeline::TimedWord& word : cue.words) {
        word.start += before;
        word.end += before;
        move(word.start, word.end);
    }
    cue.start = cue.words.front().start;
    cue.end = cue.words.back().end;
    for (timeline::TimedWord& word : cue.words) {
        word.start -= cue.start;
        word.end -= cue.start;
    }
}

}  // namespace kortavo::captions
