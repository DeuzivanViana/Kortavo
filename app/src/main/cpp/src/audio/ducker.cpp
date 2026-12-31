#include "audio/ducker.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "media/media_library.h"

namespace kortavo::audio {
namespace {

constexpr size_t kWindow = media::kSampleRate / 100;
constexpr float kLeast = -44;                         // decibels a voice has at least
constexpr float kOver = 9;                            // and over what is between the words
constexpr float kQuietest = -55, kLoudestFloor = -32;  // of what is taken for that at first
constexpr float kRise = 0.08f;                        // decibels each window: a noise that begins is one after a few seconds
constexpr int kHold = 45;                             // windows: between two words the music stays down
constexpr float kDown = 0.05f, kUp = 0.3f;            // seconds

float share(double hertz) { return static_cast<float>(1 - std::exp(-2 * std::numbers::pi * hertz / media::kSampleRate)); }

}  // namespace

void Ducker::endWindow() {
    const float level = 10 * std::log10(static_cast<float>(power_ / kWindow) + 1e-10f);
    power_ = 0;
    heard_ = 0;
    if (!knowsFloor_) floor_ = std::clamp(level, kQuietest, kLoudestFloor);
    knowsFloor_ = true;
    if (level > kLeast && level > floor_ + kOver) holds_ = kHold;
    else holds_ = std::max(holds_ - 1, 0);
    floor_ = std::max(std::min(floor_ + kRise, level), kQuietest);
}

void Ducker::hear(const float* samples, size_t frames, float* speech) {
    static const float under = share(200), over = share(3500);
    static const float down = 1 - std::exp(-1 / (kDown * media::kSampleRate)), up = 1 - std::exp(-1 / (kUp * media::kSampleRate));
    for (size_t i = 0; i < frames; i++) {
        const float now = (samples[i * 2] + samples[i * 2 + 1]) / 2;
        high_ += (now - high_) * over;
        low_ += (high_ - low_) * under;
        power_ += static_cast<double>(high_ - low_) * (high_ - low_);
        if (++heard_ == kWindow) endWindow();
        const float wanted = holds_ > 0 ? 1.0f : 0.0f;
        speech_ += (wanted - speech_) * (wanted > speech_ ? down : up);
        speech[i] = speech_;
    }
}

}  // namespace kortavo::audio
