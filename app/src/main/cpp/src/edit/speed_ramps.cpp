#include "edit/speed_ramps.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kortavo::edit {
namespace {

using timeline::Clip;
using timeline::MediaContent;
using timeline::SpeedCurve;
using Point = SpeedRamp::Point;

constexpr Point kFlat[] = {{0, 1}, {0.33, 1}, {0.67, 1}, {1, 1}};
constexpr Point kSlowMiddle[] = {{0, 2}, {0.3, 2}, {0.42, 0.35}, {0.58, 0.35}, {0.7, 2}, {1, 2}};
constexpr Point kFastMiddle[] = {{0, 0.6}, {0.25, 0.6}, {0.4, 4}, {0.6, 4}, {0.75, 0.6}, {1, 0.6}};
constexpr Point kFaster[] = {{0, 0.5}, {0.3, 0.5}, {0.7, 3}, {1, 3}};
constexpr Point kSlower[] = {{0, 3}, {0.3, 3}, {0.7, 0.5}, {1, 0.5}};
constexpr Point kBurstIn[] = {{0, 6}, {0.45, 6}, {0.6, 1}, {1, 1}};
constexpr Point kBurstOut[] = {{0, 1}, {0.4, 1}, {0.55, 6}, {1, 6}};
constexpr Point kPulse[] = {{0, 2.5}, {0.17, 0.5}, {0.33, 2.5}, {0.5, 0.5}, {0.67, 2.5}, {0.83, 0.5}, {1, 2.5}};

constexpr SpeedRamp kRamps[] = {
    {"own", "Own", kFlat},
    {"slow-middle", "Slow middle", kSlowMiddle},
    {"fast-middle", "Fast middle", kFastMiddle},
    {"faster", "Faster and faster", kFaster},
    {"slower", "Slower and slower", kSlower},
    {"burst-in", "Burst in", kBurstIn},
    {"burst-out", "Burst out", kBurstOut},
    {"pulse", "Pulse", kPulse},
};

constexpr Micros kSame = kSecond / 500;  // rounding, not a finger
constexpr Micros kReach = kSecond / 20;

}  // namespace

std::span<const SpeedRamp> speedRamps() { return kRamps; }

SpeedCurve curveOf(const SpeedRamp& ramp, const Clip& clip) {
    const auto& media = *clip.as<MediaContent>();
    const auto length = static_cast<double>(timeline::sourceLength(media, clip.duration));
    SpeedCurve curve;
    for (const Point& point : ramp.points) curve.push_back({media.sourceStart + std::llround(length * point.part), point.speed});
    return timeline::repaired(std::move(curve));
}

int rampOf(const Clip& clip) {
    const SpeedCurve& now = clip.as<MediaContent>()->curve;
    if (now.empty()) return -1;
    for (size_t i = 0; i < std::size(kRamps); i++) {
        const SpeedCurve ready = curveOf(kRamps[i], clip);
        const auto isSame = [](const timeline::SpeedPoint& a, const timeline::SpeedPoint& b) { return a.speed == b.speed && std::llabs(a.at - b.at) <= kSame; };
        if (std::equal(ready.begin(), ready.end(), now.begin(), now.end(), isSame)) return static_cast<int>(i);
    }
    return 0;
}

int speedPointAt(const Clip& clip, Micros local) {
    const auto& media = *clip.as<MediaContent>();
    int best = -1;
    double nearest = static_cast<double>(kReach);
    for (size_t i = 0; i < media.curve.size(); i++) {
        const double away = std::fabs(timeline::localTimeOf(media, static_cast<double>(media.curve[i].at)) - static_cast<double>(local));
        if (away > nearest) continue;
        best = static_cast<int>(i);
        nearest = away;
    }
    return best;
}

SpeedCurve withSpeedPoint(const Clip& clip, Micros local) {
    const auto& media = *clip.as<MediaContent>();
    SpeedCurve curve = media.curve;
    if (curve.size() < timeline::kMostSpeedPoints) curve.push_back({timeline::sourceTimeAt(media, local), timeline::speedAt(media, local)});
    return timeline::repaired(std::move(curve));
}

SpeedCurve withSpeedPointMoved(SpeedCurve curve, size_t point, Micros at, double speed) {
    if (point >= curve.size()) return curve;
    if (point + 1 < curve.size()) at = std::min(at, curve[point + 1].at - timeline::kSpeedPointRoom);
    if (point > 0) at = std::max(at, curve[point - 1].at + timeline::kSpeedPointRoom);
    curve[point] = {at, std::clamp(speed, timeline::kSlowest, timeline::kFastest)};
    return curve;
}

}  // namespace kortavo::edit
