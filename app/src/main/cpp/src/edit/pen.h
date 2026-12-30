// A shape that is made point after point. Its size grows with it, so unlike in edit/points.h places are measured in canvas
// heights from the middle of the canvas, and handles from their point.
#pragma once

#include <vector>

#include "edit/placement.h"

namespace kortavo::edit {

struct PenPoint {
    timeline::Point at, in, out;
    bool smooth = false;  // without handles of its own, it gets those that lead softly from the point before to the next

    bool operator==(const PenPoint&) const = default;
};
struct PenLine {
    std::vector<PenPoint> points;
    bool closed = false;
};

// Lines are drawn so wide, in canvas heights, until the user says otherwise.
constexpr float kPenWidth = 0.006f;

// The points of a shape made here, which is neither turned nor scaled. Empty for any other.
PenLine penLineOf(const timeline::Clip& clip);
// Two points or more. A closed one is filled, an open one is a line.
void setPenLine(timeline::Clip& clip, PenLine line);
ClipId addPenLine(Project& project, PenLine line, Color color, Micros at, Micros duration);

}  // namespace kortavo::edit
