#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <functional>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::audio {

// Two poles and two zeros, for both channels.
class Biquad {
public:
    static Biquad highPass(double hertz);
    static Biquad lowShelf(double hertz, double decibels);
    static Biquad highShelf(double hertz, double decibels);
    static Biquad bell(double hertz, double width, double decibels);

    // Goes on with the sound of `other`, which had other numbers.
    void follow(const Biquad& other) { past_ = other.past_; }
    void apply(float* samples, size_t frames);

private:
    Biquad(double b0, double b1, double b2, double a0, double a1, double a2) : b0_(b0 / a0), b1_(b1 / a0), b2_(b2 / a0), a1_(a1 / a0), a2_(a2 / a0) {}

    double b0_, b1_, b2_, a1_, a2_;
    std::array<double, 4> past_{};
};

// Takes the noise that never stops out of a sound: a fan, wind, hiss. What each pitch never gets quieter than is noise, and
// a pitch is turned down as far as it is no louder than that.
class NoiseRemover {
public:
    static constexpr size_t kWindow = 1024, kHop = kWindow / 4;  // frames; 21 ms, a new one every 5 ms
    static constexpr size_t kDelay = kWindow - kHop;

    NoiseRemover();

    // Takes kHop pairs and gives as many, those of kDelay before.
    void step(const float* in, float* out, float strength);
    // Only finds out what the noise is.
    void learn(const float* in);

private:
    static constexpr size_t kBins = kWindow / 2 + 1, kSpans = 4;

    void transform(const float* in);
    void listen();

    std::vector<float> input_, sum_;                 // pairs
    std::vector<std::complex<float>> spectrum_;      // left is the real part, right the other
    std::array<float, kBins> power_{}, smooth_{}, noise_{}, clean_{};
    std::array<std::array<float, kBins>, kSpans> spans_{};  // the least of each of the last spans of time
    size_t heard_ = 0;                                      // steps
};

// Brings what is loud and what is quiet closer together.
class Compressor {
public:
    void apply(float* samples, size_t frames, float amount);

private:
    float gain_ = 0;  // decibels
};

// All that is done to a voice before its volume, as timeline::VoiceCare says: noise, equalizer, compressor.
class VoiceCleaner {
public:
    using Source = std::function<size_t(float* samples, size_t frames)>;

    // How much sound the noise is found in.
    static constexpr Micros kLearning = kSecond * 3 / 2;

    explicit VoiceCleaner(const timeline::VoiceCare& care) { set(care); }

    // May change while it plays.
    void set(const timeline::VoiceCare& care);
    void learn(const float* samples, size_t frames);
    // Up to `frames` pairs of the cleaned source, none of them late, and how many; fewer at its end only.
    size_t read(const Source& source, float* samples, size_t frames);

private:
    void addStep(const Source& source);

    timeline::VoiceCare care_;
    std::vector<Biquad> filters_;
    NoiseRemover noise_;
    Compressor compressor_;
    std::vector<float> ready_;
    size_t owed_ = 0;  // frames read from the source and not given yet
    size_t late_ = NoiseRemover::kDelay;  // of what comes next, that much belongs before the beginning
    bool ended_ = false;
};

}  // namespace kortavo::audio
