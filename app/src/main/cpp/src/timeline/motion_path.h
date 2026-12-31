#pragma once

#include <memory>
#include <vector>

#include "base/time.h"

namespace kortavo::timeline {

// How far what a video shows has moved since the first point: by the hand that held the camera, mostly. In heights of the
// picture, and radians around its middle.
struct Shift {
    float x = 0, y = 0, turn = 0;

    bool operator==(const Shift&) const = default;
};

struct MotionPath {
    Micros from = 0, step = kSecond / 30;  // of the points, in the file
    std::vector<Shift> points;

    Micros end() const { return from + step * static_cast<Micros>(points.empty() ? 0 : points.size() - 1); }
    bool operator==(const MotionPath&) const = default;
};

// Never changed once it is there, so all copies of a project share it.
template <typename Path>
struct Shared {
    std::shared_ptr<const Path> path;

    explicit operator bool() const { return path != nullptr; }
    const Path& operator*() const { return *path; }
    const Path* operator->() const { return path.get(); }
    bool operator==(const Shared& other) const { return path == other.path || (path && other.path && *path == *other.path); }
};
using SharedPath = Shared<MotionPath>;

}  // namespace kortavo::timeline
