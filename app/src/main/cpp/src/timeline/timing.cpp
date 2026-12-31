#include "timeline/timing.h"

#include <algorithm>
#include <cmath>

namespace kortavo::timeline {
namespace {

constexpr float kFades = 4.6f;  // what is left of a hit at its end is a hundredth
constexpr Hit kNoHit{.strength = 0, .since = 1000, .count = 0};
constexpr auto kTail = static_cast<Micros>(kLongestHit * kSecond);

float finite(float value, float least, float most, float otherwise) { return std::isfinite(value) ? std::clamp(value, least, most) : otherwise; }

Hit after(float seconds, int count, float lasts) { return {std::exp(-seconds * kFades / std::max(lasts, kShortestHit)), seconds, count}; }

Hit bySpeed(const Timing& timing, Micros time) {
    const double beats = toSeconds(time) * std::max(timing.rate, kSlowestRate), whole = std::floor(beats);
    return after(static_cast<float>((beats - whole) / std::max(timing.rate, kSlowestRate)), static_cast<int>(whole), timing.lasts);
}

// The last of the moments that has come already, when only each `every`th counts.
Hit byMoments(std::span<const Micros> moments, Micros time, int every, float lasts) {
    const auto come = std::upper_bound(moments.begin(), moments.end(), time) - moments.begin();
    if (come == 0) return kNoHit;
    const auto count = (come - 1) / std::max(every, 1);
    return after(static_cast<float>(toSeconds(time - moments[static_cast<size_t>(count * std::max(every, 1))])), static_cast<int>(count), lasts);
}

}  // namespace

Hit hitAt(const Timing& timing, std::span<const Micros> marks, Micros local, Micros from, Micros start) {
    const auto shift = static_cast<Micros>(timing.shift * kSecond);
    switch (timing.by) {
        case Rhythm::Always: break;
        case Rhythm::Speed: return bySpeed(timing, local - from - shift);
        case Rhythm::Marks: return marks.empty() ? bySpeed(timing, local - from - shift) : byMoments(marks, start + local - shift, timing.every, timing.lasts);
        case Rhythm::Points: return byMoments(timing.points, local - shift, 1, timing.lasts);
    }
    return {};
}

void togglePoint(Timing& timing, Micros local, Micros reach) {
    const auto near = std::find_if(timing.points.begin(), timing.points.end(), [&](Micros point) { return std::abs(point - local) <= reach; });
    if (near != timing.points.end()) timing.points.erase(near);
    else if (timing.points.size() < kMostPoints) timing.points.insert(std::upper_bound(timing.points.begin(), timing.points.end(), local), local);
}

void movePoints(Timing& timing, Micros by) {
    for (Micros& point : timing.points) point -= by;
    std::erase_if(timing.points, [](Micros point) { return point < -kTail; });
}

void dropPointsAfter(Timing& timing, Micros local) {
    std::erase_if(timing.points, [local](Micros point) { return point >= local; });
}

void repair(Timing& timing) {
    constexpr Timing kFresh{};
    timing.rate = finite(timing.rate, kSlowestRate, kFastestRate, kFresh.rate);
    timing.lasts = finite(timing.lasts, kShortestHit, kLongestHit, kFresh.lasts);
    timing.shift = finite(timing.shift, -kMostShift, kMostShift, 0);
    timing.every = std::clamp(timing.every, 1, kMostSkipped);
    constexpr Micros kLatest = 1000 * 3600 * kSecond;
    std::erase_if(timing.points, [](Micros point) { return point < -kTail || point > kLatest; });
    std::sort(timing.points.begin(), timing.points.end());
    timing.points.erase(std::unique(timing.points.begin(), timing.points.end()), timing.points.end());
    if (timing.points.size() > kMostPoints) timing.points.resize(kMostPoints);
}

}  // namespace kortavo::timeline
