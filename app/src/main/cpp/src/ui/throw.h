#pragma once

#include <algorithm>
#include <cmath>

namespace kortavo::ui {

// How something thrown with a finger slows down: air holds it at first, and brakes bring it to a stop soon after. With air
// alone it would creep on for seconds. Speeds are in units a second.
inline float slowed(float speed, float elapsed) {
    constexpr float kAir = 4;         // a second
    constexpr float kBrakes = 1900;   // units a second, each second
    constexpr float kBelow = kBrakes / kAir;
    // Worked out for the whole time, so that it goes as far on every phone, however many frames it draws.
    const float left = (std::abs(speed) + kBelow) * std::exp(-kAir * elapsed) - kBelow;
    return left <= 0 ? 0 : std::copysign(left, speed);
}

}  // namespace kortavo::ui
