#include "audio/voice_cleaner.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "media/media_library.h"

namespace kortavo::audio {
namespace {

using Complex = std::complex<float>;

constexpr double kTurn = 2 * std::numbers::pi;
constexpr double kRumble = 70, kBass = 180, kMiddle = 2500, kTreble = 7000;  // hertz

constexpr float kSmoothing = 0.8f;            // of the power of a pitch, from step to step; with more, the gaps in a voice are not reached
constexpr size_t kSpan = 75;                  // steps, 0.4 s: longer than a syllable
constexpr float kLeastToMean = 5;             // the least of a noise lies that much under what it is on the whole
constexpr float kNothing = 1e-9f;             // power: files often begin with digital silence, which tells nothing about the noise
constexpr float kMemory = 0.95f;              // of how clean a pitch was; with less, single tones chirp in what is left
constexpr float kDeepest = 30;                // decibels the noise goes down at most

constexpr size_t kLook = 16;                  // frames between two looks of the compressor
constexpr float kAttack = 0.005f, kRelease = 0.15f;  // seconds

float fromDecibels(float decibels) { return std::pow(10.0f, decibels / 20); }

// In place, for NoiseRemover::kWindow numbers. Backwards without the division.
void fourier(std::vector<Complex>& values, bool backwards) {
    constexpr size_t kSize = NoiseRemover::kWindow;
    static const std::vector<Complex> turns = [] {
        std::vector<Complex> made(kSize / 2);
        for (size_t i = 0; i < made.size(); i++) made[i] = Complex(std::polar(1.0, -kTurn * static_cast<double>(i) / kSize));
        return made;
    }();
    for (size_t i = 1, j = 0; i < kSize; i++) {
        size_t bit = kSize / 2;
        for (; j & bit; bit /= 2) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(values[i], values[j]);
    }
    for (size_t length = 2; length <= kSize; length *= 2) {
        for (size_t from = 0; from < kSize; from += length) {
            for (size_t i = 0; i < length / 2; i++) {
                const Complex turn = backwards ? std::conj(turns[i * (kSize / length)]) : turns[i * (kSize / length)];
                Complex &a = values[from + i], &b = values[from + i + length / 2];
                const Complex turned{b.real() * turn.real() - b.imag() * turn.imag(), b.real() * turn.imag() + b.imag() * turn.real()};
                b = a - turned;
                a += turned;
            }
        }
    }
}

// The root of a Hann window: laid on before and after, four of them over each other make 2 everywhere.
const std::vector<float>& window() {
    static const std::vector<float> made = [] {
        std::vector<float> all(NoiseRemover::kWindow);
        for (size_t i = 0; i < all.size(); i++) all[i] = static_cast<float>(std::sin(std::numbers::pi * static_cast<double>(i) / static_cast<double>(all.size())));
        return all;
    }();
    return made;
}

}  // namespace

// ---------------------------------------------------------------- the equalizer, by Robert Bristow-Johnson's cookbook

Biquad Biquad::highPass(double hertz) {
    const double w = kTurn * hertz / media::kSampleRate, c = std::cos(w), alpha = std::sin(w) / std::numbers::sqrt2;
    return {(1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha};
}

Biquad Biquad::lowShelf(double hertz, double decibels) {
    const double a = std::pow(10, decibels / 40), w = kTurn * hertz / media::kSampleRate, c = std::cos(w), s = std::sqrt(2 * a) * std::sin(w);
    return {a * ((a + 1) - (a - 1) * c + s), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - s), (a + 1) + (a - 1) * c + s, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - s};
}

Biquad Biquad::highShelf(double hertz, double decibels) {
    const double a = std::pow(10, decibels / 40), w = kTurn * hertz / media::kSampleRate, c = std::cos(w), s = std::sqrt(2 * a) * std::sin(w);
    return {a * ((a + 1) + (a - 1) * c + s), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - s), (a + 1) - (a - 1) * c + s, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - s};
}

Biquad Biquad::bell(double hertz, double width, double decibels) {
    const double a = std::pow(10, decibels / 40), w = kTurn * hertz / media::kSampleRate, c = std::cos(w), alpha = std::sin(w) / (2 * width);
    return {1 + alpha * a, -2 * c, 1 - alpha * a, 1 + alpha / a, -2 * c, 1 - alpha / a};
}

void Biquad::apply(float* samples, size_t frames) {
    for (size_t c = 0; c < 2; c++) {
        double one = past_[c * 2], two = past_[c * 2 + 1];
        for (size_t i = c; i < frames * 2; i += 2) {
            const double in = samples[i], out = b0_ * in + one;
            one = b1_ * in - a1_ * out + two;
            two = b2_ * in - a2_ * out;
            samples[i] = static_cast<float>(out);
        }
        past_[c * 2] = one;
        past_[c * 2 + 1] = two;
    }
}

// ---------------------------------------------------------------- noise

NoiseRemover::NoiseRemover() : input_(kWindow * 2), sum_(kWindow * 2), spectrum_(kWindow) {}

void NoiseRemover::transform(const float* in) {
    std::copy(input_.begin() + kHop * 2, input_.end(), input_.begin());
    std::copy(in, in + kHop * 2, input_.end() - kHop * 2);
    for (size_t i = 0; i < kWindow; i++) spectrum_[i] = Complex(input_[i * 2], input_[i * 2 + 1]) * window()[i];
    fourier(spectrum_, false);
    // Of both channels together: turned down by the same, a voice stays where it is between left and right.
    for (size_t bin = 0; bin < kBins; bin++) power_[bin] = (std::norm(spectrum_[bin]) + std::norm(spectrum_[(kWindow - bin) % kWindow])) / 2;
}

void NoiseRemover::listen() {
    float all = 0;
    for (const float power : power_) all += power;
    if (heard_ == 0 && all < kNothing) return;
    const bool isFirst = heard_ == 0, begins = heard_ % kSpan == 0;
    std::array<float, kBins>& now = spans_[heard_ / kSpan % kSpans];
    const size_t known = std::min(heard_ / kSpan + 1, kSpans);
    for (size_t bin = 0; bin < kBins; bin++) {
        smooth_[bin] = isFirst ? power_[bin] : smooth_[bin] * kSmoothing + power_[bin] * (1 - kSmoothing);
        now[bin] = begins ? smooth_[bin] : std::min(now[bin], smooth_[bin]);
        float least = now[bin];
        for (size_t span = 0; span < known; span++) least = std::min(least, spans_[span][bin]);
        noise_[bin] = least * kLeastToMean;
    }
    heard_++;
}

void NoiseRemover::learn(const float* in) {
    transform(in);
    listen();
}

void NoiseRemover::step(const float* in, float* out, float strength) {
    transform(in);
    listen();
    const float floor = fromDecibels(-kDeepest * strength);
    for (size_t bin = 0; bin < kBins; bin++) {
        const float noise = std::max(noise_[bin], kNothing);
        // How much more than noise there is, mostly as it was a moment ago (Ephraim and Malah).
        const float more = kMemory * clean_[bin] / noise + (1 - kMemory) * std::max(power_[bin] / noise - 1, 0.0f);
        const float kept = more / (1 + more);
        clean_[bin] = kept * kept * power_[bin];
        const float gain = strength > 0 ? std::max(kept, floor) : 1.0f;
        spectrum_[bin] *= gain;
        if (bin > 0 && bin < kWindow / 2) spectrum_[kWindow - bin] *= gain;
    }
    fourier(spectrum_, true);
    constexpr float kScale = 1.0f / (2 * kWindow);
    for (size_t i = 0; i < kWindow; i++) {
        sum_[i * 2] += spectrum_[i].real() * window()[i] * kScale;
        sum_[i * 2 + 1] += spectrum_[i].imag() * window()[i] * kScale;
    }
    std::copy(sum_.begin(), sum_.begin() + kHop * 2, out);
    std::copy(sum_.begin() + kHop * 2, sum_.end(), sum_.begin());
    std::fill(sum_.end() - kHop * 2, sum_.end(), 0.0f);
}

// ---------------------------------------------------------------- compressor

void Compressor::apply(float* samples, size_t frames, float amount) {
    if (amount <= 0 && gain_ == 0) return;
    // What is over the threshold goes on with a part of its loudness, and then everything comes up.
    const float threshold = -12 - 18 * amount, part = 1 - 1 / (1 + 3 * amount), raise = -threshold * part * 0.5f * std::min(amount * 4, 1.0f);
    static const float attack = 1 - std::exp(-static_cast<float>(kLook) / (kAttack * media::kSampleRate)), release = 1 - std::exp(-static_cast<float>(kLook) / (kRelease * media::kSampleRate));
    for (size_t at = 0; at < frames; at += kLook) {
        const size_t count = std::min(kLook, frames - at);
        float peak = 1e-6f;
        for (size_t i = at * 2; i < (at + count) * 2; i++) peak = std::max(peak, std::fabs(samples[i]));
        const float wanted = raise - std::max(20 * std::log10(peak) - threshold, 0.0f) * part;
        const float from = fromDecibels(gain_);
        gain_ += (wanted - gain_) * (wanted < gain_ ? attack : release);
        const float to = fromDecibels(gain_);
        for (size_t i = 0; i < count; i++) {
            const float gain = from + (to - from) * static_cast<float>(i) / static_cast<float>(count);
            samples[(at + i) * 2] *= gain;
            samples[(at + i) * 2 + 1] *= gain;
        }
    }
}

// ---------------------------------------------------------------- all of it

void VoiceCleaner::set(const timeline::VoiceCare& care) {
    if (!filters_.empty() && care == care_) return;
    care_ = care;
    std::vector<Biquad> filters{Biquad::highPass(care.noise > 0 ? kRumble : 1), Biquad::lowShelf(kBass, care.bass), Biquad::bell(kMiddle, 0.8, care.middle), Biquad::highShelf(kTreble, care.treble)};
    for (size_t i = 0; i < filters_.size(); i++) filters[i].follow(filters_[i]);
    filters_ = std::move(filters);
}

void VoiceCleaner::learn(const float* samples, size_t frames) {
    for (size_t at = 0; at + NoiseRemover::kHop <= frames; at += NoiseRemover::kHop) noise_.learn(samples + at * 2);
}

void VoiceCleaner::addStep(const Source& source) {
    constexpr size_t kHop = NoiseRemover::kHop;
    std::array<float, kHop * 2> in{}, out;
    const size_t got = ended_ ? 0 : source(in.data(), kHop);
    ended_ = got < kHop;
    owed_ += got;
    std::fill(in.begin() + static_cast<std::ptrdiff_t>(got * 2), in.end(), 0.0f);
    noise_.step(in.data(), out.data(), care_.noise);
    const size_t early = std::min(late_, kHop);
    late_ -= early;
    const size_t count = kHop - early;
    float* const samples = out.data() + early * 2;
    for (Biquad& filter : filters_) filter.apply(samples, count);
    compressor_.apply(samples, count, care_.even);
    ready_.insert(ready_.end(), samples, samples + count * 2);
}

size_t VoiceCleaner::read(const Source& source, float* samples, size_t frames) {
    while (ready_.size() < frames * 2 && (!ended_ || ready_.size() < owed_ * 2)) addStep(source);
    const size_t count = std::min({frames, ready_.size() / 2, owed_});
    std::copy_n(ready_.begin(), count * 2, samples);
    ready_.erase(ready_.begin(), ready_.begin() + static_cast<std::ptrdiff_t>(count * 2));
    owed_ -= count;
    return count;
}

}  // namespace kortavo::audio
