#include "timeline/speed_curve.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace kortavo::timeline {
namespace {

constexpr double kEven = 1e-9;  // below it a speed does not change

// The way between two points. The speed grows with the place, so the time is a logarithm.
struct Stretch {
    double from, length, speed, growth;  // growth: of the speed, for each microsecond of the file

    Stretch(const SpeedPoint& a, const SpeedPoint& b)
        : from(static_cast<double>(a.at)), length(static_cast<double>(b.at - a.at)), speed(a.speed), growth((b.speed - a.speed) / length) {}

    double timeTo(double way) const {
        const double part = growth * way / speed;
        return std::fabs(part) < kEven ? way / speed : way / speed * std::log1p(part) / part;
    }
    double wayAfter(double time) const {
        const double part = growth * time;
        return std::fabs(part) < kEven ? time * speed : time * speed * std::expm1(part) / part;
    }
};

// Since the first point.
double timeAt(const SpeedCurve& curve, double place) {
    const double before = place - static_cast<double>(curve.front().at);
    if (before <= 0) return before / curve.front().speed;
    double time = 0;
    for (size_t i = 0; i + 1 < curve.size(); i++) {
        const Stretch stretch(curve[i], curve[i + 1]);
        if (place < stretch.from + stretch.length) return time + stretch.timeTo(place - stretch.from);
        time += stretch.timeTo(stretch.length);
    }
    return time + (place - static_cast<double>(curve.back().at)) / curve.back().speed;
}

double placeAt(const SpeedCurve& curve, double time) {
    if (time <= 0) return static_cast<double>(curve.front().at) + time * curve.front().speed;
    for (size_t i = 0; i + 1 < curve.size(); i++) {
        const Stretch stretch(curve[i], curve[i + 1]);
        const double whole = stretch.timeTo(stretch.length);
        if (time < whole) return stretch.from + stretch.wayAfter(time);
        time -= whole;
    }
    return static_cast<double>(curve.back().at) + time * curve.back().speed;
}

}  // namespace

double speedAt(const SpeedCurve& curve, double place) {
    if (place <= static_cast<double>(curve.front().at)) return curve.front().speed;
    for (size_t i = 0; i + 1 < curve.size(); i++) {
        if (place >= static_cast<double>(curve[i + 1].at)) continue;
        const Stretch stretch(curve[i], curve[i + 1]);
        return stretch.speed + stretch.growth * (place - stretch.from);
    }
    return curve.back().speed;
}

double timeBetween(const SpeedCurve& curve, double from, double to) { return timeAt(curve, to) - timeAt(curve, from); }

double placeAfter(const SpeedCurve& curve, double from, double time) { return placeAt(curve, timeAt(curve, from) + time); }

SpeedCurve between(const SpeedCurve& curve, Micros from, Micros to) {
    SpeedCurve part;
    if (curve.front().at < from) part.push_back({from, speedAt(curve, static_cast<double>(from))});
    std::copy_if(curve.begin(), curve.end(), std::back_inserter(part), [&](const SpeedPoint& point) { return point.at >= from && point.at <= to; });
    if (curve.back().at > to) part.push_back({to, speedAt(curve, static_cast<double>(to))});
    return part;
}

SpeedCurve withRoom(SpeedCurve curve) {
    for (size_t i = 1; i < curve.size(); i++) curve[i].at = std::max(curve[i].at, curve[i - 1].at + kSpeedPointRoom);
    return curve;
}

SpeedCurve repaired(SpeedCurve curve) {
    std::erase_if(curve, [](const SpeedPoint& point) { return !std::isfinite(point.speed); });
    std::stable_sort(curve.begin(), curve.end(), [](const SpeedPoint& a, const SpeedPoint& b) { return a.at < b.at; });
    SpeedCurve sound;
    for (SpeedPoint point : curve) {
        if (sound.size() == kMostSpeedPoints) break;
        if (!sound.empty() && point.at < sound.back().at + kSpeedPointRoom) continue;
        point.speed = std::clamp(point.speed, kSlowest, kFastest);
        sound.push_back(point);
    }
    return sound;
}

}  // namespace kortavo::timeline
