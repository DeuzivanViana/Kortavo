#pragma once

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace kortavo::audio {

// Plays sound faster or slower. With `keepPitch` voices stay themselves (WSOLA: short pieces laid over each other where
// they fit best); without, it is a tape at another speed. The speed may change on the way. All sound is in pairs, left and right.
class TimeStretcher {
public:
    // Reads the sound at its normal speed: fills `samples` with up to `frames` pairs and returns how many.
    using Source = std::function<size_t(float* samples, size_t frames)>;

    // Where in the source the sound is after so many pairs: that times the speed when it is always the same.
    using Way = std::function<double(double frames)>;

    TimeStretcher(double speed, bool keepPitch);
    TimeStretcher(Way way, bool keepPitch) : way_(std::move(way)), keepPitch_(keepPitch) {}

    // Silence once the source has ended.
    void read(const Source& source, float* samples, size_t frames);

private:
    void fill(const Source& source, size_t frames);
    void drop(size_t frames);
    void readTape(const Source& source, float* samples, size_t frames);
    void readPieces(const Source& source, float* samples, size_t frames);
    void addPiece(const Source& source);
    size_t bestOffset(size_t near) const;

    // How far the source goes on while the next `frames` pairs are made.
    double advance(size_t frames);

    Way way_;  // empty: as it is
    bool keepPitch_;
    std::vector<float> input_;   // read but not used up yet
    std::vector<float> output_;  // made but not taken yet
    std::vector<float> tail_;    // the end of the last piece, which fades into the next
    double position_ = 0;        // in input_, of the next piece or sample
    double made_ = 0, reached_ = 0;  // pairs so far, and where in the source that is
};

}  // namespace kortavo::audio
