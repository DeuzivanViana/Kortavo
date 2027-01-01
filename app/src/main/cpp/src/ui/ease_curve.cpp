#include "ui/ease_curve.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kortavo::ui {
namespace {

using timeline::Easing;

constexpr float kHighest = 1.6f, kLowest = -0.6f;  // of the curve, so that it can overshoot
constexpr float kSpeedPart = 0.3f;                 // of the height, for the fastest moment

// Hundredths matter between two keyframes.
std::string secondsText(Micros time) {
    char text[24];
    std::snprintf(text, sizeof text, "%.2f s", toSeconds(time));
    return text;
}

}  // namespace

void EaseCurve::draw(Painter& p, const Rect& rect, const Shown& shown, const std::function<void(const Easing&)>& change, const std::function<void()>& release) {
    const Easing& easing = shown.easing;
    p.canvas.fill(rect, color::raised, p.u(radius::medium));
    const Rect box{rect.x + p.u(50), rect.y + p.u(6), rect.w - p.u(62), rect.h - p.u(26)};
    const auto placeOf = [&](float x, float y) { return Point{box.x + x * box.w, box.y + (kHighest - y) / (kHighest - kLowest) * box.h}; };
    const auto level = [&](float at, float strength) { p.canvas.line(placeOf(0, at), placeOf(1, at), color::line.withAlpha(strength), p.u(1)); };
    for (int i = -2; i <= 6; i++) level(static_cast<float>(i) / 4, i == 0 || i == 4 ? 1 : 0.4f);
    for (int i = 0; i <= 8; i++) p.canvas.line(placeOf(static_cast<float>(i) / 8, kHighest), placeOf(static_cast<float>(i) / 8, kLowest), color::line.withAlpha(i % 4 == 0 ? 0.9f : 0.4f), p.u(1));

    for (size_t i = 0; i < shown.levels.size(); i++) {
        const float at = static_cast<float>(i) / 2;
        p.label({rect.x + p.u(4), placeOf(0, at).y - p.u(8), p.u(42), p.u(16)}, shown.levels[i], Font::Small, at == 0.5f ? color::faint : color::muted, Side::Right);
        const Micros time = shown.from + static_cast<Micros>(static_cast<double>(shown.to - shown.from) * at);
        const Side side = at == 0 ? Side::Left : at == 1 ? Side::Right : Side::Center;
        p.label({box.x, box.bottom() + p.u(2), box.w, p.u(16)}, secondsText(time), Font::Small, at == 0.5f ? color::faint : color::muted, side);
    }

    constexpr int kSteps = 64;
    std::array<float, kSteps + 1> values;
    for (int i = 0; i <= kSteps; i++) values[static_cast<size_t>(i)] = easing.at(static_cast<float>(i) / kSteps);
    const auto way = [&values](int i) { return std::fabs(values[static_cast<size_t>(i)] - values[static_cast<size_t>(i - 1)]); };
    float fastest = 0;
    for (int i = 1; i <= kSteps; i++) fastest = std::max(fastest, way(i));
    const auto speedAt = [&](int i) { return Point{box.x + (static_cast<float>(i) - 0.5f) / kSteps * box.w, box.bottom() - way(i) / std::max(fastest, 1e-6f) * box.h * kSpeedPart}; };
    for (int i = 2; i <= kSteps; i++) p.canvas.line(speedAt(i - 1), speedAt(i), color::accent.withAlpha(0.4f), p.u(1.2f));
    for (int i = 1; i <= kSteps; i++) p.canvas.line(placeOf(static_cast<float>(i - 1) / kSteps, values[static_cast<size_t>(i - 1)]), placeOf(static_cast<float>(i) / kSteps, values[static_cast<size_t>(i)]), color::text, p.u(2));
    p.label({box.x, box.y, box.w - p.u(4), p.u(16)}, "Speed", Font::Small, color::accent.withAlpha(0.7f), Side::Right);

    // Where the playhead is.
    const float now = std::clamp(static_cast<float>(shown.now - shown.from) / static_cast<float>(std::max<Micros>(shown.to - shown.from, 1)), 0.0f, 1.0f);
    const Point dot = placeOf(now, easing.at(now));
    p.canvas.line({dot.x, box.y}, {dot.x, box.bottom()}, color::accent.withAlpha(0.6f), p.u(1));
    p.canvas.fill({dot.x - p.u(5), dot.y - p.u(5), p.u(10), p.u(10)}, color::accent, p.u(5));
    if (easing.kind != Easing::Kind::Curve) return;
    for (const bool first : {true, false}) {
        const Point end = placeOf(first ? 0 : 1, first ? 0 : 1), handle = first ? placeOf(easing.x1, easing.y1) : placeOf(easing.x2, easing.y2);
        p.canvas.line(end, handle, color::key, p.u(1.4f));
        p.canvas.fill({handle.x - p.u(6), handle.y - p.u(6), p.u(12), p.u(12)}, color::key, p.u(6));
        p.onDrag(Rect{handle.x, handle.y, 0, 0}.inset(-p.u(20), -p.u(20)),
                 {.begin = [this, easing](Point) { held_ = easing; },
                  .move = [this, first, box, change](Point, Point delta) {
                      Easing to = held_;
                      float &x = first ? to.x1 : to.x2, &y = first ? to.y1 : to.y2;
                      x = std::clamp(x + delta.x / box.w, 0.0f, 1.0f);
                      y = std::clamp(y - delta.y / box.h * (kHighest - kLowest), kLowest, kHighest);
                      change(to);
                  },
                  .end = [release](Point) { release(); }});
    }
}

}  // namespace kortavo::ui
