#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "base/time.h"

namespace kortavo::audio {

// What the ear would tap its foot to.
struct Rhythm {
    double tempo = 0;           // beats a minute; 0: there is no steady beat
    std::vector<Micros> beats;  // evenly, also where the drums pause
    size_t firstBar = 0;        // which of the beats begins a bar of four
    std::vector<Micros> hits;   // sudden loud moments, steady or not
};

enum class RhythmStep { EveryBeat, EverySecond, EveryBar, Hits };
std::vector<Micros> momentsOf(const Rhythm& rhythm, RhythmStep step);

// Hears music once from its beginning to its end, in blocks of any size, and then tells its rhythm. A sound that begins is
// a jump in the loudness of the bass, the middle or the treble. The distance at which those jumps repeat is the tempo, and
// the beats are the evenly spaced moments that meet the most of them.
class RhythmFinder {
public:
    void hear(const float* samples, size_t frames);  // pairs of samples
    Rhythm found() const;

private:
    void endWindow();

    // Filters and sums of the window that is being heard.
    float low_ = 0, middle_ = 0;
    double sums_[3] = {};
    std::array<double, 3> past_[3] = {};
    size_t heard_ = 0;
    float before_[3] = {};
    std::vector<float> jumps_, bass_;  // one for each window
};

}  // namespace kortavo::audio
