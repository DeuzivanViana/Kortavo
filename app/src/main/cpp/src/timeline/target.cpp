#include "timeline/target.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kortavo::timeline {
namespace {

constexpr float kSmallest = 0.01f;

Carry::Place turned(float x, float y, float degrees) {
    const float angle = degrees * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle);
    return {x * c - y * s, x * s + y * c};
}

}  // namespace

Carry::Place Carry::carried(float x, float y) const {
    if (!moves) return {x, y};
    const Place way = turned((x - fromX) * scale, (y - fromY) * scale, turn);
    return {toX + way.x, toY + way.y};
}

Carry::Place Carry::undone(float x, float y) const {
    if (!moves) return {x, y};
    const Place way = turned(x, y, -turn);
    return {way.x / scale, way.y / scale};
}

Carry::Place Carry::own(float x, float y) const {
    if (!moves) return {x, y};
    const Place way = undone(x - toX, y - toY);
    return {fromX + way.x, fromY + way.y};
}

Carry carryOf(const Pin& pin, const Spot& now) {
    Carry carry{pin.from.x, pin.from.y, now.x, now.y};
    if (pin.size) carry.scale = std::max(now.size, kSmallest) / std::max(pin.from.size, kSmallest);
    if (pin.turn) carry.turn = now.turn - pin.from.turn;
    carry.moves = pin.place;
    carry.hidden = pin.hides && !now.seen;
    return carry;
}

}  // namespace kortavo::timeline
