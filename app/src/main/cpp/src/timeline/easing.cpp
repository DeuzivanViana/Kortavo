#include "timeline/easing.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kortavo::timeline {
namespace {

using Kind = Easing::Kind;

struct Point2 {
    float x = 0, y = 0;
};

constexpr EasingEntry kEasings[] = {
    {"smooth", "Smooth", {}},
    {"glide", "Flow", {Kind::Glide}},
    {"linear", "Linear", {Kind::Curve, 0.33f, 0.33f, 0.67f, 0.67f}},
    {"out", "Slow down", {Kind::Curve, 0.1f, 0.7f, 0.3f, 1}},
    {"in", "Speed up", {Kind::Curve, 0.7f, 0, 0.9f, 0.3f}},
    {"snap", "Snap", {Kind::Curve, 0.85f, 0, 0.15f, 1}},
    {"over", "Overshoot", {Kind::Curve, 0.3f, 1.55f, 0.6f, 1}},
    {"back", "Wind up", {Kind::Curve, 0.4f, -0.5f, 0.7f, 0.6f}},
    {"elastic", "Elastic", {Kind::Elastic}},
    {"bounce", "Bounce", {Kind::Bounce}},
    {"hold", "Hold", {Kind::Hold}},
};

float bezier(float a, float b, float s) { return ((1 - 3 * b + 3 * a) * s + (3 * b - 6 * a)) * s * s + 3 * a * s; }

float mix(float a, float b, float s) { return a + (b - a) * s; }

// Where along a curve the time `t` is. Time only goes forward along it, so halving finds the place.
float placeAt(const Easing& curve, float t) {
    const float a = std::clamp(curve.x1, 0.0f, 1.0f), b = std::clamp(curve.x2, 0.0f, 1.0f);
    float low = 0, high = 1;
    for (int i = 0; i < 16; i++) {
        const float middle = (low + high) / 2;
        (bezier(a, b, middle) < t ? low : high) = middle;
    }
    return (low + high) / 2;
}

constexpr float kFlat = 0.0001f;  // a part of a curve that leads nowhere has no handles in parts of its way

// Of the two handles of a part of a curve that begins at `from` and ends at `to`.
Easing partOf(Point2 from, Point2 first, Point2 second, Point2 to, const Easing& otherwise) {
    const float across = to.x - from.x, up = to.y - from.y;
    if (std::fabs(across) < kFlat || std::fabs(up) < kFlat) return otherwise;
    return {Kind::Curve, (first.x - from.x) / across, (first.y - from.y) / up, (second.x - from.x) / across, (second.y - from.y) / up};
}

float bounce(float t) {
    constexpr float kFall = 7.5625f, kPart = 2.75f;
    if (t < 1 / kPart) return kFall * t * t;
    if (t < 2 / kPart) return kFall * (t - 1.5f / kPart) * (t - 1.5f / kPart) + 0.75f;
    if (t < 2.5f / kPart) return kFall * (t - 2.25f / kPart) * (t - 2.25f / kPart) + 0.9375f;
    return kFall * (t - 2.625f / kPart) * (t - 2.625f / kPart) + 0.984375f;
}

}  // namespace

float Easing::at(float t) const {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    switch (kind) {
        case Kind::Hold: return 0;
        case Kind::Bounce: return bounce(t);
        case Kind::Elastic: return 1 - std::exp2(-9 * t) * std::cos(t * 2 * std::numbers::pi_v<float> * 2.75f) * (1 - t * t * t);
        case Kind::Glide: return t * t * (3 - 2 * t);
        case Kind::Curve: break;
    }
    if (x1 == y1 && x2 == y2) return t;
    return bezier(y1, y2, placeAt(*this, t));
}

// De Casteljau: the two halves together are the same curve.
Easing Easing::from(float t) const {
    if (kind != Kind::Curve || t <= 0 || t >= 1) return *this;
    const float s = placeAt(*this, t);
    const Point2 begin{bezier(x1, x2, s), bezier(y1, y2, s)};
    const Point2 first{mix(mix(x1, x2, s), mix(x2, 1, s), s), mix(mix(y1, y2, s), mix(y2, 1, s), s)};
    return partOf(begin, first, {mix(x2, 1, s), mix(y2, 1, s)}, {1, 1}, *this);
}

Easing Easing::until(float t) const {
    if (kind != Kind::Curve || t <= 0 || t >= 1) return *this;
    const float s = placeAt(*this, t);
    const Point2 end{bezier(x1, x2, s), bezier(y1, y2, s)};
    const Point2 second{mix(mix(0, x1, s), mix(x1, x2, s), s), mix(mix(0, y1, s), mix(y1, y2, s), s)};
    return partOf({0, 0}, {mix(0, x1, s), mix(0, y1, s)}, second, end, *this);
}

std::span<const EasingEntry> easings() { return kEasings; }

Easing easingNamed(std::string_view id) {
    const auto found = std::find_if(std::begin(kEasings), std::end(kEasings), [id](const EasingEntry& entry) { return entry.id == id; });
    return (found == std::end(kEasings) ? kEasings[0] : *found).easing;
}

}  // namespace kortavo::timeline
