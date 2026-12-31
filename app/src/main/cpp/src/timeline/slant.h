// What makes a picture lean: its rows are pushed aside, and its columns up and down. Done to a picture after it is stretched
// and before it is turned.
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace kortavo::timeline {

constexpr float kMostSlant = 80;  // degrees: at 90 nothing would be left

struct Slant {
    float x = 0, y = 0;  // how far aside for a step down, and how far down for a step aside

    static Slant ofDegrees(float x, float y) {
        const auto pushed = [](float degrees) { return std::tan(std::clamp(degrees, -kMostSlant, kMostSlant) * std::numbers::pi_v<float> / 180); };
        return {pushed(x), pushed(y)};
    }

    // One after the other, so that the picture keeps its area and never collapses into a line.
    std::pair<float, float> place(float atX, float atY) const {
        const float down = atY + y * atX;
        return {atX + x * down, down};
    }
    std::pair<float, float> undone(float atX, float atY) const {
        const float across = atX - x * atY;
        return {across, atY - y * across};
    }
    bool operator==(const Slant&) const = default;
};

// Half the size of the upright box around a rectangle that is slanted and then turned, by degrees.
inline std::pair<float, float> reachOf(float width, float height, const Slant& slant, float rotation) {
    const float angle = rotation * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle);
    float across = 0, down = 0;
    for (const float side : {-1.0f, 1.0f}) {
        const auto [x, y] = slant.place(width / 2 * side, height / 2);
        across = std::max(across, std::fabs(x * c - y * s));
        down = std::max(down, std::fabs(x * s + y * c));
    }
    return {across, down};
}

}  // namespace kortavo::timeline
