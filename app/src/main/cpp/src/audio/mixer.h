#pragma once

#include <map>
#include <memory>
#include <vector>

#include "audio/ducker.h"
#include "audio/time_stretcher.h"
#include "audio/voice_cleaner.h"
#include "media/media_library.h"
#include "timeline/project.h"

namespace kortavo::audio {

// Turns down what is louder than a speaker can play, for as long as it is, and leaves everything else as it was. Cutting it
// off or bending it would crackle.
class Limiter {
public:
    void apply(float* samples, size_t frames);

private:
    std::vector<float> gains_;
    float gain_ = 1;
};

// Turns a project into sound: every clip that is heard, at its speed, with its volume and fades. The preview and the
// export use the same mixer, so what was heard is what is exported.
class Mixer {
public:
    explicit Mixer(media::MediaLibrary& library) : library_(library) {}

    // Writes `frames` pairs of samples from `time` on. Calls that follow each other make one sound without seams.
    void mix(const timeline::Project& project, Micros time, float* samples, size_t frames);

private:
    // A clip being played: its file, open at the right place.
    struct Voice {
        std::unique_ptr<media::AudioReader> reader;  // null: the file cannot be read
        TimeStretcher stretcher;
        std::unique_ptr<VoiceCleaner> cleaner;  // null: nothing is done to it
        timeline::MediaContent media;
        Micros start;      // of the clip
        Micros next;       // the time that continues without a seek
        bool used = true;
        bool renewed = false;  // its decoder had failed
    };

    // Whether the sound of a clip goes on in that of its neighbours, as after a split. Nothing may be heard of such a cut.
    struct Joins {
        const timeline::Clip* before = nullptr;  // the one this goes on from
        bool after = false;
    };

    // The group a clip is in: the part of its time that is heard, and how loud that is.
    struct Around {
        const timeline::Clip& group;
        const Around* next;  // the group this one is in

        Micros outside(Micros inside) const;
        float gainAt(Micros inside) const;
        float duck() const;
    };
    struct Span {
        Micros from, to;
    };

    // The music that makes room for voices comes after all others: `speech_` is then what was heard in those.
    void mixWithRoom(const timeline::Project& project, Micros time, Span heard, float* samples, size_t frames);
    // `time`, `heard` and what `around` gets count from the start of these tracks.
    void mixTracks(const timeline::Project& project, const std::vector<timeline::Track>& tracks, Micros time, Span heard, const Around* around, float* samples, size_t frames);
    Voice& voiceFor(const timeline::Project& project, const timeline::Clip& clip, const timeline::Clip* before, Micros time);
    // Opens the file of a clip that begins soon, so that its cut does not wait for it.
    void prepare(const timeline::Project& project, const timeline::Clip& clip);
    void add(const timeline::Project& project, const timeline::Clip& clip, const Joins& joins, Micros time, Span heard, const Around* around, float* samples, size_t frames);

    media::MediaLibrary& library_;
    std::map<timeline::ClipId, Voice> voices_;
    std::vector<float> scratch_;
    Limiter limiter_;
    Ducker ducker_;
    Micros duckerNext_ = -1;  // the time it goes on at
    std::vector<float> speech_;
    bool makesRoom_ = false;  // which clips are mixed now
    bool mayPrepare_ = false;  // one file for each block: opening takes time
};

// Turns pairs of samples around, the last one first.
void reverse(float* samples, size_t frames);

// The volume of a clip at a time from its start, fades included.
float gainAt(const timeline::Clip& clip, Micros local);

}  // namespace kortavo::audio
