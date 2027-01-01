#include "audio/pcm_converter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "media/media_library.h"

namespace kortavo::audio {
namespace {

constexpr float kCenterShare = 0.7071f, kWithCenter = 1 / (1 + kCenterShare);
constexpr int kReach = 16;     // straight lines between samples would add a hiss to high tones
constexpr size_t kPlaces = 256;
constexpr double kPass = 0.94;  // of what the lower rate can hold

// A sinc under a Blackman window; `x` in input frames, `reach` where it ends.
double weight(double x, double cut, double reach) {
    if (std::fabs(x) >= reach) return 0;
    const double angle = std::numbers::pi * x, part = std::numbers::pi * x / reach;
    const double wave = std::fabs(x) < 1e-9 ? cut : std::sin(angle * cut) / angle;
    return wave * (0.42 + 0.5 * std::cos(part) + 0.08 * std::cos(2 * part));
}

// A decoder that knows nothing says 0.
int rateOf(int rate) { return std::max(rate, 1); }
size_t channelsOf(int channels) { return static_cast<size_t>(std::max(channels, 1)); }

}  // namespace

PcmConverter::PcmConverter(int rate, int channels) : channels_(channelsOf(channels)), rate_(rateOf(rate)), step_(static_cast<double>(rate_) / media::kSampleRate) {
    if (step_ == 1) return;
    const double wide = std::max(1.0, step_);
    reach_ = static_cast<size_t>(std::ceil(kReach * wide));
    weights_.resize((kPlaces + 1) * 2 * reach_);
    for (size_t place = 0; place <= kPlaces; place++) {
        float* const row = weights_.data() + place * 2 * reach_;
        double sum = 0;
        for (size_t i = 0; i < 2 * reach_; i++) {
            const double x = static_cast<double>(i) - static_cast<double>(reach_ - 1) - static_cast<double>(place) / kPlaces;
            row[i] = static_cast<float>(weight(x, kPass / wide, static_cast<double>(reach_)));
            sum += row[i];
        }
        for (size_t i = 0; i < 2 * reach_; i++) row[i] /= static_cast<float>(sum);
    }
    input_.assign(reach_ * 2, 0.0f);
    position_ = static_cast<double>(reach_);
}

bool PcmConverter::takes(int rate, int channels) const { return rateOf(rate) == rate_ && channelsOf(channels) == channels_; }

void PcmConverter::append(const float* samples, size_t frames) {
    input_.reserve(input_.size() + frames * 2);
    for (size_t i = 0; i < frames; i++) {
        const float* in = samples + i * channels_;
        for (size_t side = 0; side < 2; side++) {
            // From three on the third is in the middle, where voices are.
            input_.push_back(channels_ == 1 ? in[0] : channels_ == 2 ? in[side] : (in[side] + in[2] * kCenterShare) * kWithCenter);
        }
    }
}

void PcmConverter::convert(const float* samples, size_t frames, std::vector<float>& out) {
    append(samples, frames);
    if (reach_ == 0) {
        out.insert(out.end(), input_.begin(), input_.end());
        input_.clear();
        return;
    }
    write(static_cast<double>(input_.size() / 2) - static_cast<double>(reach_), out);
}

void PcmConverter::finish(std::vector<float>& out) {
    if (reach_ == 0) return;
    const auto end = static_cast<double>(input_.size() / 2);
    input_.resize(input_.size() + reach_ * 2, 0.0f);
    write(end, out);
}

void PcmConverter::write(double end, std::vector<float>& out) {
    for (; position_ < end; position_ += step_) {
        const auto at = static_cast<size_t>(position_);
        const double place = (position_ - static_cast<double>(at)) * kPlaces;
        const auto row = static_cast<size_t>(place);
        const auto part = static_cast<float>(place - static_cast<double>(row));
        const float *a = weights_.data() + row * 2 * reach_, *b = a + 2 * reach_, *in = input_.data() + (at + 1 - reach_) * 2;
        float left = 0, right = 0;
        for (size_t i = 0; i < 2 * reach_; i++) {
            const float share = a[i] + (b[i] - a[i]) * part;
            left += in[i * 2] * share;
            right += in[i * 2 + 1] * share;
        }
        out.push_back(left);
        out.push_back(right);
    }
    const size_t used = std::min(static_cast<size_t>(position_), input_.size() / 2) - std::min(reach_, static_cast<size_t>(position_));
    input_.erase(input_.begin(), input_.begin() + static_cast<std::ptrdiff_t>(used * 2));
    position_ -= static_cast<double>(used);
}

}  // namespace kortavo::audio
