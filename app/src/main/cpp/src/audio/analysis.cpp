#include "audio/analysis.h"

#include <algorithm>
#include <cmath>

namespace kortavo::audio {
namespace {

constexpr size_t kPeakWindow = media::kSampleRate / Waveform::kPerSecond;

// Calls `each(samples, frames)` for the whole sound, in blocks of `frames`.
template <typename Each>
void forEachBlock(media::AudioReader& reader, size_t frames, const Progress& progress, Each each) {
    std::vector<float> block(frames * 2);
    reader.seek(0);
    while (!progress.cancelled()) {
        progress.waitWhileHeld();
        const size_t got = reader.read(block.data(), frames);
        if (got == 0) return;
        each(block.data(), got);
    }
}

}  // namespace

float Waveform::peak(Micros from, Micros to) const {
    const auto index = [this](Micros time) {
        return static_cast<size_t>(std::clamp<Micros>(time * kPerSecond / kSecond, 0, static_cast<Micros>(peaks.size())));
    };
    const size_t first = index(from), last = std::max(index(to), std::min(first + 1, peaks.size()));
    return first >= last ? 0.0f : *std::max_element(peaks.begin() + static_cast<std::ptrdiff_t>(first), peaks.begin() + static_cast<std::ptrdiff_t>(last));
}

Loudness loudnessOf(media::AudioReader& reader, Micros from, Micros to, Progress& progress) {
    constexpr size_t kWindow = media::kSampleRate / 10;
    constexpr double kSilence = 1e-5;        // power: 50 dB under the loudest there is
    constexpr double kFarBelow = 0.1;        // 10 dB under the average: pauses, breath
    Loudness loudness;
    std::vector<double> powers;
    std::vector<float> block(kWindow * 2);
    reader.seek(from);
    const int64_t all = media::timeToSamples(to - from);
    for (int64_t left = all; left > 0 && !progress.cancelled();) {
        const size_t got = reader.read(block.data(), static_cast<size_t>(std::min<int64_t>(left, kWindow)));
        if (got == 0) break;
        left -= static_cast<int64_t>(got);
        double power = 0;
        for (size_t i = 0; i < got * 2; i++) {
            power += static_cast<double>(block[i]) * block[i];
            loudness.peak = std::max(loudness.peak, std::abs(block[i]));
        }
        powers.push_back(power / static_cast<double>(got * 2));
        progress.count(media::samplesToTime(all - left), media::samplesToTime(all), Progress::Unit::Micros);
    }
    const auto averageOver = [&powers](double least) {
        double sum = 0;
        size_t count = 0;
        for (const double power : powers) {
            if (power < least) continue;
            sum += power;
            count++;
        }
        return count == 0 ? 0.0 : sum / static_cast<double>(count);
    };
    loudness.level = static_cast<float>(std::sqrt(averageOver(std::max(averageOver(kSilence) * kFarBelow, kSilence))));
    return loudness;
}

Waveform waveformOf(media::AudioReader& reader, const Progress& progress) {
    Waveform waveform;
    forEachBlock(reader, kPeakWindow, progress, [&](const float* samples, size_t frames) {
        float peak = 0;
        for (size_t i = 0; i < frames * 2; i++) peak = std::max(peak, std::fabs(samples[i]));
        waveform.peaks.push_back(std::min(peak, 1.0f));
    });
    return waveform;
}

}  // namespace kortavo::audio
