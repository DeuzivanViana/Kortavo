// Changes of a path, point by point. Places are as in timeline::Node; `size` is half the size of what they are places of, without
// which nobody knows what a right angle is.
#pragma once

#include <optional>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::edit {

using timeline::Point;
using timeline::Path;

struct NodePlace {
    size_t contour = 0, node = 0;

    auto operator<=>(const NodePlace&) const = default;
};
enum class Handle { In, Out };

bool exists(const Path& path, NodePlace place);
size_t nodeCount(const Path& path);

// A point on the way after `after`, at `part` of it (0 to 1). The form stays as it is, at all times. None when there
// is no way, or there are too many points.
std::optional<NodePlace> insertNode(Path& path, NodePlace after, float part);
// A new point after `after`, where it was not before.
std::optional<NodePlace> addNode(Path& path, NodePlace after, Point at);
// Contours with less than two points go with their last ones.
void removeNodes(Path& path, std::vector<NodePlace> places);

void moveNodes(Path& path, const std::vector<NodePlace>& places, Micros time, Point by);
void moveHandle(Path& path, NodePlace place, Handle handle, Micros time, Point to, Point size);
void setRound(Path& path, const std::vector<NodePlace>& places, Micros time, float round);
// Curved, with handles in one line; or a corner, straight on both sides.
void setSmooth(Path& path, const std::vector<NodePlace>& places, bool smooth, Point size);

// A small square beside the middle, for the user to form. None when there are too many points.
std::optional<size_t> addContour(Path& path, Point size);
std::optional<size_t> duplicateContour(Path& path, size_t contour);
void removeContour(Path& path, size_t contour);

// ---------------------------------------------------------------- keyframes, of all points together
bool isMoving(const Path& path);
bool hasKey(const Path& path, Micros time);
std::vector<Micros> keyTimes(const Path& path);
void setKey(Path& path, Micros time, bool on);
void setEasing(Path& path, Micros time, const timeline::Easing& easing);

}  // namespace kortavo::edit
