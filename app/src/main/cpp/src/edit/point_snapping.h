// Where a point of a path sticks while it is moved: at the middle of the shape, in line with other points, on a grid.
// Places and `size` are as in edit/points.h.
#pragma once

#include <optional>
#include <vector>

#include "edit/points.h"

namespace kortavo::edit {

// The lines of the grid lie so far apart, in canvas heights.
constexpr float kPointGrid = 0.025f;

struct PointSnap {
    Point place;                              // where to go
    std::optional<float> guideAcross, guideDown;  // the line it stuck to besides the grid: x of an upright one, y of a level one
};

// The places the points that stay offer to those of `moving`.
std::vector<Point> restingPoints(const ShapeContent& shape, const std::vector<NodePlace>& moving, Micros time);
// Each direction by itself: in line with the middle or another point within `reach`, in canvas heights, or else on the
// nearest line of the grid.
PointSnap snapPoint(const std::vector<Point>& resting, Point place, Point size, float reach);
// The end of a handle, turned to the next step of 15 degrees when it is near one; as long as it was.
Point snapHandle(Point end, Point size);

}  // namespace kortavo::edit
