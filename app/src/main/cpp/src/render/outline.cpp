#include <cmath>
#include <numbers>

#include "render/frame_painter.h"

namespace kortavo::render {
namespace {

timeline::Point turned(float x, float y, float degrees) {
    const float angle = degrees * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle);
    return {x * c - y * s, x * s + y * c};
}

}  // namespace

std::array<timeline::Point, 4> Outline::corners() const {
    std::array<timeline::Point, 4> all{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    for (timeline::Point& corner : all) {
        const auto [atX, atY] = slant.place(corner.x * width / 2, corner.y * height / 2);
        const timeline::Point to = turned(atX, atY, rotation);
        corner = {x + to.x, y + to.y};
    }
    return all;
}

bool Outline::contains(timeline::Point at) const {
    const timeline::Point upright = turned(at.x - x, at.y - y, -rotation);
    const auto [atX, atY] = slant.undone(upright.x, upright.y);
    return std::fabs(atX) <= width / 2 && std::fabs(atY) <= height / 2;
}

}  // namespace kortavo::render
