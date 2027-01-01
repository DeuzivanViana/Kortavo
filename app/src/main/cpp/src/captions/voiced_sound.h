#pragma once

#include <optional>

#include "captions/spoken_language.h"
#include "captions/transcriber.h"

namespace kortavo::captions {

// What a recognizer hears of a sound: all of it but the long silences. Whisper takes for granted that somebody speaks within
// the first second of what it hears, so the words of a voice that comes later would be spread from there to the voice.
class VoicedSound {
public:
    // `voices` are where somebody speaks, in order. Without any the recognizer shall decide, and hears everything.
    // `whole` has to outlive this.
    VoicedSound(const Speech& whole, const std::vector<Stretch>& voices);

    const Speech& speech() const { return shortened_ ? *shortened_ : whole_; }
    // Parts of what is heard, each from at most `longest` samples of the whole sound: voices far apart can speak in different
    // languages, however close they are now.
    std::vector<Stretch> stretches(size_t longest) const;
    // When in the whole sound that is which is heard at `heard`.
    Micros timeOf(Micros heard) const;
    // Gives a cue, and its words, the times they have in the whole sound.
    void putBack(Cue& cue) const;

private:
    // A part that is heard in one go: where it begins in what is heard, and where it is in the whole sound.
    struct Piece {
        size_t heard = 0;
        Stretch said;
    };
    const Piece& pieceAt(Micros heard) const;
    size_t heardBefore(size_t said) const;

    const Speech& whole_;
    std::optional<Speech> shortened_;  // empty: nothing was left out
    std::vector<Piece> pieces_;
};

}  // namespace kortavo::captions
