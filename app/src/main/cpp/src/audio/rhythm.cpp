#include "audio/rhythm.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "media/media_library.h"

namespace kortavo::audio {
namespace {

constexpr size_t kWindow = media::kSampleRate / 100;  // 10 ms
constexpr double kWindowsPerMinute = 6000;
constexpr float kBass = 0.02f, kTreble = 0.41f;       // of the filters: about 150 Hz and 4 kHz
constexpr float kContrast = 100;                      // how much quiet sounds count besides loud ones
constexpr float kLeast = 0.15f;                       // of a jump, in that measure
constexpr double kSlowest = 60, kFastest = 190, kUsual = 120, kSpread = 0.9;  // beats a minute, and octaves around the usual
constexpr double kSteady = 0.12;                      // how alike the music and itself a beat later have to be
constexpr double kStiffness = 100;                    // of the beats against the jumps between them
constexpr size_t kAround = 40;                        // windows on each side a hit is compared with
constexpr size_t kFewest = 4;                         // sounds make a rhythm
constexpr Micros kClosestHits = kSecond / 5;

Micros timeOf(size_t window) { return static_cast<Micros>(window) * kSecond / 100; }

// Without what is there all the time, and as large in every piece of music.
std::vector<float> evened(const std::vector<float>& jumps) {
    std::vector<float> result(jumps.size());
    std::vector<double> sums(jumps.size() + 1);
    std::partial_sum(jumps.begin(), jumps.end(), sums.begin() + 1, std::plus<double>());
    double power = 0;
    for (size_t i = 0; i < jumps.size(); i++) {
        const size_t from = i > kAround ? i - kAround : 0, to = std::min(i + kAround + 1, jumps.size());
        result[i] = std::max(0.0f, jumps[i] - static_cast<float>((sums[to] - sums[from]) / static_cast<double>(to - from)));
        power += static_cast<double>(result[i]) * result[i];
    }
    const auto scale = static_cast<float>(std::sqrt(power / static_cast<double>(std::max<size_t>(jumps.size(), 1))));
    if (scale > 1e-4f) {
        for (float& value : result) value /= scale;
    } else {
        std::fill(result.begin(), result.end(), 0.0f);
    }
    return result;
}

// The distance between two beats in windows, 0 when nothing repeats.
double periodOf(const std::vector<float>& jumps) {
    const auto shortest = static_cast<size_t>(kWindowsPerMinute / kFastest), longest = static_cast<size_t>(kWindowsPerMinute / kSlowest);
    if (jumps.size() < longest * 3) return 0;
    // A drum is never exactly on the window, so its neighbours count too.
    std::vector<float> soft(jumps.size());
    for (size_t i = 0; i < jumps.size(); i++) soft[i] = jumps[i] + 0.5f * ((i > 0 ? jumps[i - 1] : 0) + (i + 1 < jumps.size() ? jumps[i + 1] : 0));
    const auto alike = [&soft](size_t lag) {
        if (lag >= soft.size()) return 0.0;
        double sum = 0;
        for (size_t i = lag; i < soft.size(); i++) sum += static_cast<double>(soft[i]) * soft[i - lag];
        return sum / static_cast<double>(soft.size() - lag);
    };
    const double itself = alike(0);
    if (itself <= 0) return 0;
    std::vector<double> score(longest + 2);
    for (size_t lag = shortest - 1; lag < score.size(); lag++) {
        const double octaves = std::log2(kWindowsPerMinute / static_cast<double>(lag) / kUsual) / kSpread;
        score[lag] = (alike(lag) + 0.5 * alike(lag * 2) + 0.25 * alike(lag * 4)) / itself / 1.75 * std::exp(-0.5 * octaves * octaves);
    }
    const auto best = static_cast<size_t>(std::max_element(score.begin() + static_cast<std::ptrdiff_t>(shortest), score.end() - 1) - score.begin());
    if (score[best] < kSteady) return 0;
    // Between the windows: the top of the parabola through three of them.
    const double a = score[best - 1], b = score[best], c = score[best + 1], bend = a - 2 * b + c;
    return static_cast<double>(best) + (bend < 0 ? std::clamp(0.5 * (a - c) / bend, -0.5, 0.5) : 0);
}

// The row of windows, about a period apart, that meets the most jumps.
std::vector<size_t> beatsAlong(const std::vector<float>& jumps, double period) {
    const auto nearest = static_cast<size_t>(period / 2), farthest = static_cast<size_t>(period * 2);
    std::vector<double> score(jumps.size());
    std::vector<size_t> before(jumps.size(), SIZE_MAX);
    for (size_t i = 0; i < jumps.size(); i++) {
        double best = 0;
        for (size_t way = nearest; way <= farthest && way <= i; way++) {
            const double stretch = std::log(static_cast<double>(way) / period), sum = score[i - way] - kStiffness * stretch * stretch;
            if (sum <= best) continue;
            best = sum;
            before[i] = i - way;
        }
        score[i] = jumps[i] + best;
    }
    std::vector<size_t> beats;
    const auto last = score.end() - std::min<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(period), static_cast<std::ptrdiff_t>(score.size()));
    for (auto at = static_cast<size_t>(std::max_element(last, score.end()) - score.begin()); at != SIZE_MAX; at = before[at]) beats.push_back(at);
    std::reverse(beats.begin(), beats.end());
    return beats;
}

std::vector<Micros> hitsIn(const std::vector<float>& jumps) {
    constexpr float kClear = 2.2f;  // times the usual jump
    std::vector<Micros> hits;
    for (size_t i = 0; i < jumps.size(); i++) {
        const auto from = jumps.begin() + static_cast<std::ptrdiff_t>(i > 3 ? i - 3 : 0), to = jumps.begin() + static_cast<std::ptrdiff_t>(std::min(i + 4, jumps.size()));
        if (jumps[i] < kClear || jumps[i] < *std::max_element(from, to)) continue;
        if (hits.empty() || timeOf(i) - hits.back() >= kClosestHits) hits.push_back(timeOf(i));
    }
    return hits;
}

}  // namespace

std::vector<Micros> momentsOf(const Rhythm& rhythm, RhythmStep step) {
    if (step == RhythmStep::Hits || rhythm.beats.empty()) return rhythm.hits;
    const size_t every = step == RhythmStep::EveryBeat ? 1 : step == RhythmStep::EverySecond ? 2 : 4;
    std::vector<Micros> moments;
    for (size_t i = rhythm.firstBar % every; i < rhythm.beats.size(); i += every) moments.push_back(rhythm.beats[i]);
    return moments;
}

void RhythmFinder::hear(const float* samples, size_t frames) {
    for (size_t i = 0; i < frames; i++) {
        const float mono = (samples[i * 2] + samples[i * 2 + 1]) / 2;
        low_ += (mono - low_) * kBass;
        middle_ += (mono - middle_) * kTreble;
        const float parts[3] = {low_, middle_ - low_, mono - middle_};
        for (size_t part = 0; part < 3; part++) sums_[part] += static_cast<double>(parts[part]) * parts[part];
        if (++heard_ == kWindow) endWindow();
    }
}

void RhythmFinder::endWindow() {
    float jump = 0;
    for (size_t part = 0; part < 3; part++) {
        // Over four windows, or the waves of a low chord would count as jumps.
        double power = sums_[part];
        for (const double past : past_[part]) power += past;
        std::rotate(past_[part].begin(), past_[part].begin() + 1, past_[part].end());
        past_[part].back() = sums_[part];
        const float loud = std::log1p(kContrast * static_cast<float>(std::sqrt(power / (kWindow * (past_[part].size() + 1)))));
        const float up = std::max(0.0f, loud - before_[part]);
        if (part == 0) bass_.push_back(up);
        jump += up;
        before_[part] = loud;
        sums_[part] = 0;
    }
    jumps_.push_back(jump < kLeast ? 0 : jump);  // a steady sound trembles a little too
    heard_ = 0;
}

Rhythm RhythmFinder::found() const {
    Rhythm rhythm;
    const std::vector<float> jumps = evened(jumps_);
    rhythm.hits = hitsIn(jumps);
    const double period = rhythm.hits.size() < kFewest ? 0 : periodOf(jumps);
    if (period == 0) return rhythm;
    const std::vector<size_t> beats = beatsAlong(jumps, period);
    if (beats.size() < kFewest) return rhythm;
    // Most of them have to be heard.
    const auto heard = std::count_if(beats.begin(), beats.end(), [&jumps](size_t beat) {
        const auto from = jumps.begin() + static_cast<std::ptrdiff_t>(beat > 3 ? beat - 3 : 0), to = jumps.begin() + static_cast<std::ptrdiff_t>(std::min(beat + 4, jumps.size()));
        return *std::max_element(from, to) > 0.5f;
    });
    if (static_cast<size_t>(heard) * 2 < beats.size()) return rhythm;
    rhythm.tempo = kWindowsPerMinute * static_cast<double>(beats.size() - 1) / static_cast<double>(beats.back() - beats.front());
    // Bars begin where the bass is strongest.
    double heaviest = -1;
    for (size_t first = 0; first < 4; first++) {
        double weight = 0;
        size_t count = 0;
        for (size_t i = first; i < beats.size(); i += 4, count++) {
            for (size_t window = beats[i] > 2 ? beats[i] - 2 : 0; window < std::min(beats[i] + 3, bass_.size()); window++) weight += bass_[window];
        }
        weight /= static_cast<double>(std::max<size_t>(count, 1));
        if (weight <= heaviest) continue;
        heaviest = weight;
        rhythm.firstBar = first;
    }
    for (const size_t beat : beats) rhythm.beats.push_back(timeOf(beat));
    return rhythm;
}

}  // namespace kortavo::audio
