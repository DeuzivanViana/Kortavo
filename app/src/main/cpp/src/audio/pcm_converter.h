#pragma once

#include <cstddef>
#include <vector>

namespace kortavo::audio {

// Turns the sound of a decoder, of any rate and number of channels, into pairs at media::kSampleRate.
class PcmConverter {
public:
    PcmConverter(int rate, int channels);
    // Whether it was made for sound like this. A decoder may give another from one block to the next.
    bool takes(int rate, int channels) const;

    // Appends the converted sound to `out`. Blocks that follow each other join without a click. The last few samples come
    // with the next block, as each needs those after it.
    void convert(const float* samples, size_t frames, std::vector<float>& out);
    // What is left, when no block follows.
    void finish(std::vector<float>& out);

private:
    void append(const float* samples, size_t frames);
    void write(double end, std::vector<float>& out);

    size_t channels_;
    int rate_;
    double step_;            // input frames for each output frame
    size_t reach_ = 0;       // how many input frames on each side an output frame is made of
    std::vector<float> weights_;  // for kPlaces places between two input frames, 2 * reach_ of them each
    std::vector<float> input_;    // pairs, beginning reach_ before the next one needed
    double position_ = 0;         // of the next output frame in input_
};

}  // namespace kortavo::audio
