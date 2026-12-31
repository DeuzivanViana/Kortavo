#pragma once

#include <cstddef>

namespace kortavo::audio {

// Hears where somebody speaks, for the music to make room. A voice comes and goes in the pitches of speech; a noise that
// stays the same is none.
class Ducker {
public:
    // Writes for each pair how much there is to make room for, from 0 to 1. It changes softly.
    void hear(const float* samples, size_t frames, float* speech);

private:
    void endWindow();

    float low_ = 0, high_ = 0;  // of the filters
    double power_ = 0;
    size_t heard_ = 0;     // frames of this window
    float floor_ = 0;      // decibels: how loud it is between the words
    bool knowsFloor_ = false;
    int holds_ = 0;        // windows until silence counts as a pause
    float speech_ = 0;
};

}  // namespace kortavo::audio
