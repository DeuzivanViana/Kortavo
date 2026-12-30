#include "edit/point_snapping.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kortavo::edit {
namespace {

constexpr float kTurn = std::numbers::pi_v<float> / 12;   // 15 degrees
constexpr float kTurnReach = std::numbers::pi_v<float> / 45;  // 4 degrees

struct Stuck {
    float place;
    std::optional<float> guide;
};

Stuck snapAlong(std::vector<float> lines, float place, float size, float reach) {
    lines.push_back(0);
    const float within = reach / size;
    const float nearest = *std::min_element(lines.begin(), lines.end(), [place](float a, float b) { return std::fabs(a - place) < std::fabs(b - place); });
    if (std::fabs(nearest - place) <= within) return {nearest, nearest};
    const float step = kPointGrid / size;
    return {std::round(place / step) * step, std::nullopt};
}

}  // namespace

std::vector<Point> restingPoints(const ShapeContent& shape, const std::vector<NodePlace>& moving, Micros time) {
    std::vector<Point> resting;
    for (size_t c = 0; c < shape.path.size(); c++) {
        for (size_t i = 0; i < shape.path[c].nodes.size(); i++) {
            if (std::find(moving.begin(), moving.end(), NodePlace{c, i}) != moving.end()) continue;
            const timeline::Node& node = shape.path[c].nodes[i];
            resting.push_back({node.x.at(time), node.y.at(time)});
        }
    }
    return resting;
}

PointSnap snapPoint(const std::vector<Point>& resting, Point place, Point size, float reach) {
    std::vector<float> upright, level;
    for (const Point point : resting) {
        upright.push_back(point.x);
        level.push_back(point.y);
    }
    const Stuck x = snapAlong(std::move(upright), place.x, size.x, reach), y = snapAlong(std::move(level), place.y, size.y, reach);
    return {{x.place, y.place}, x.guide, y.guide};
}

Point snapHandle(Point end, Point size) {
    const float x = end.x * size.x, y = end.y * size.y, length = std::hypot(x, y);
    if (length <= 0) return end;
    const float angle = std::atan2(y, x), step = std::round(angle / kTurn) * kTurn;
    if (std::fabs(angle - step) > kTurnReach) return end;
    return {std::cos(step) * length / size.x, std::sin(step) * length / size.y};
}

}  // namespace kortavo::edit
