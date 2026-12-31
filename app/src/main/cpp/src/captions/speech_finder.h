#pragma once

#include "captions/transcriber.h"

namespace kortavo::captions {

// Finds when somebody speaks, by loudness over the background, and leaves the text to the user: captions that are in
// the right place already. It goes the whole way a recognizer will go.
class SpeechFinder final : public Transcriber {
public:
    // What ends a phrase, and what is one.
    struct Hearing {
        Micros pause = kSecond * 38 / 100;    // this long without a voice
        Micros shortest = kSecond / 5;        // below it was a click
        Micros longest = 4 * kSecond;         // a new one begins then, even if nobody paused
        float quietShare = 0.2f;              // how much of the sound is taken for background, at least
    };

    SpeechFinder() = default;
    explicit SpeechFinder(const Hearing& hearing) : hearing_(hearing) {}

    std::string id() const override { return "speech-finder"; }
    std::string name() const override { return "Find the speech"; }
    std::string description() const override { return "An empty caption for each phrase"; }
    bool writesText() const override { return false; }
    Status transcribe(const Speech& speech, const Request& request, Progress& progress, TranscriptionWatch& watch, std::vector<Transcript>& found) override;

private:
    Hearing hearing_;
};

}  // namespace kortavo::captions
