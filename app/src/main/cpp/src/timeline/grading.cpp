#include "timeline/grading.h"

#include <algorithm>
#include <cmath>

namespace kortavo::timeline {
namespace {

float steepness(const TonePoint& from, const TonePoint& to) { return (to.y - from.y) / std::max(to.x - from.x, 1e-6f); }

// How steep the curve is in a point: that of both sides, but level at a peak, so that it does not swing over it
// (the monotone way of Fritsch and Butland).
float slopeAt(const ToneCurve& curve, size_t i) {
    if (i == 0) return steepness(curve[0], curve[1]);
    if (i + 1 == curve.size()) return steepness(curve[i - 1], curve[i]);
    const float before = steepness(curve[i - 1], curve[i]), after = steepness(curve[i], curve[i + 1]);
    if (before * after <= 0) return 0;
    const float left = curve[i].x - curve[i - 1].x, right = curve[i + 1].x - curve[i].x;
    return 3 * (left + right) / ((2 * right + left) / before + (right + 2 * left) / after);
}

}  // namespace

float toneAt(const ToneCurve& curve, float x) {
    if (curve.empty()) return x;
    if (x <= curve.front().x) return curve.front().y;
    if (x >= curve.back().x) return curve.back().y;
    const auto next = std::upper_bound(curve.begin(), curve.end(), x, [](float at, const TonePoint& point) { return at < point.x; });
    const auto i = static_cast<size_t>(next - curve.begin()) - 1;
    const TonePoint &from = curve[i], &to = curve[i + 1];
    const float length = to.x - from.x, t = (x - from.x) / length, t2 = t * t, t3 = t2 * t;
    const float y = from.y * (2 * t3 - 3 * t2 + 1) + to.y * (3 * t2 - 2 * t3) + length * (slopeAt(curve, i) * (t3 - 2 * t2 + t) + slopeAt(curve, i + 1) * (t3 - t2));
    return std::clamp(y, 0.0f, 1.0f);
}

Grading at(const GradingOf<Animated>& grading, Micros time) {
    Grading now{grading.lut, grading.lutAmount.at(time), grading.curves, {}};
    for (size_t i = 0; i < now.hues.size(); i++) now.hues[i] = {grading.hues[i].hue.at(time), grading.hues[i].saturation.at(time), grading.hues[i].lightness.at(time)};
    return now;
}

HueShift shiftAt(const Grading& grading, float hue) {
    hue -= std::floor(hue / 360) * 360;
    size_t i = kHues.size() - 1;
    while (i > 0 && kHues[i] > hue) i--;
    const size_t next = (i + 1) % kHues.size();
    const float t = std::clamp((hue - kHues[i]) / ((next == 0 ? 360 : kHues[next]) - kHues[i]), 0.0f, 1.0f), much = t * t * (3 - 2 * t);
    const HueShift &from = grading.hues[i], &to = grading.hues[next];
    return {std::lerp(from.hue, to.hue, much), std::lerp(from.saturation, to.saturation, much), std::lerp(from.lightness, to.lightness, much)};
}

}  // namespace kortavo::timeline
