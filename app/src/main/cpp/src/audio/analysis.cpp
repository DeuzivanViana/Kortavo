#include "audio/analysis.h"

#include <algorithm>
#include <cmath>

namespace kortavo::audio {
namespace {

constexpr size_t kPointFrames = media::kSampleRate / Waveform::kPerSecond;

uint8_t packed(float loud) { return static_cast<uint8_t>(std::clamp(loud, 0.0f, 1.0f) * 255 + 0.5f); }

}  // namespace

std::optional<Loudness> Waveform::between(Micros from, Micros to) const {
    const auto all = static_cast<int64_t>(pieces.size() * kPerPiece);
    const auto pointAt = [all](Micros time) { return std::clamp<int64_t>(time / (kSecond / kPerSecond), 0, all); };
    const int64_t first = pointAt(from), last = std::max(pointAt(to), std::min(first + 1, all));
    int peak = 0;
    double power = 0;
    int64_t count = 0;
    for (int64_t i = first; i < last; i++) {
        const auto at = static_cast<size_t>(i);
        const Piece* const piece = pieces[at / kPerPiece].get();
        if (piece == nullptr) continue;
        const int level = piece->levels[at % kPerPiece];
        peak = std::max<int>(peak, piece->peaks[at % kPerPiece]);
        power += level * level;
        count++;
    }
    if (count == 0) return std::nullopt;
    return Loudness{static_cast<float>(std::sqrt(power / static_cast<double>(count)) / 255), static_cast<float>(peak) / 255};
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

std::optional<Waveform::Piece> waveformPiece(media::AudioReader& reader, const Progress& progress) {
    Waveform::Piece piece;
    std::array<float, kPointFrames * 2> samples;
    for (size_t point = 0; point < Waveform::kPerPiece; point++) {
        progress.waitWhileHeld();
        if (progress.cancelled()) return std::nullopt;
        const size_t got = reader.read(samples.data(), kPointFrames);
        float peak = 0, power = 0;
        for (size_t i = 0; i < got * 2; i++) {
            peak = std::max(peak, std::fabs(samples[i]));
            power += samples[i] * samples[i];
        }
        piece.peaks[point] = packed(peak);
        piece.levels[point] = packed(std::sqrt(power / static_cast<float>(kPointFrames * 2)));
        if (got < kPointFrames) break;
    }
    if (reader.failed()) return std::nullopt;
    return piece;
}

}  // namespace kortavo::audio
