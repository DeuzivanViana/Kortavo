// Ready ways for the speed to change within a clip, and what a finger does to one.
#pragma once

#include <span>
#include <string_view>

#include "timeline/clip.h"

namespace kortavo::edit {

struct SpeedRamp {
    struct Point {
        double part, speed;  // part: of what the clip shows of its file
    };
    std::string_view id, label;
    std::span<const Point> points;
};
std::span<const SpeedRamp> speedRamps();

// The ramp over all that `clip` shows of its file.
timeline::SpeedCurve curveOf(const SpeedRamp& ramp, const timeline::Clip& clip);
// Which one the clip has, if nobody has changed it since; -1: none.
int rampOf(const timeline::Clip& clip);

// The point a finger means at a time of the clip; -1: none.
int speedPointAt(const timeline::Clip& clip, Micros local);
// One more, with the speed there is now. Nothing changes but that it can be moved.
timeline::SpeedCurve withSpeedPoint(const timeline::Clip& clip, Micros local);
// One of them to another place, but not over its neighbours, and another speed.
timeline::SpeedCurve withSpeedPointMoved(timeline::SpeedCurve curve, size_t point, Micros at, double speed);

}  // namespace kortavo::edit
