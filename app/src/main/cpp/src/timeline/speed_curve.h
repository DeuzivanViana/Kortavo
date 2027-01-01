// How fast a file plays from one place in it to the next. The points belong to places in the file and not to times of the
// clip: so a cut leaves them where they are, and both halves go on as the whole did.
#pragma once

#include <vector>

#include "base/time.h"

namespace kortavo::timeline {

struct SpeedPoint {
    Micros at = 0;  // in the file
    double speed = 1;

    bool operator==(const SpeedPoint&) const = default;
};

// By place, each at least kSpeedPointRoom after the one before. Between two the speed goes evenly from one to the other;
// before the first and after the last it stays.
using SpeedCurve = std::vector<SpeedPoint>;

constexpr double kSlowest = 0.1, kFastest = 10;
constexpr Micros kSpeedPointRoom = kSecond / 100;
constexpr size_t kMostSpeedPoints = 64;

// These want a curve with points in it.
double speedAt(const SpeedCurve& curve, double place);
// How long it plays from one place to another; below 0 when that lies before.
double timeBetween(const SpeedCurve& curve, double from, double to);
// Where it is after it has played for `time` from `from` on.
double placeAfter(const SpeedCurve& curve, double from, double time);

// The same speeds from one place to another, without the points beyond them.
SpeedCurve between(const SpeedCurve& curve, Micros from, Micros to);
// Points that are too near to the one before move on until there is room.
SpeedCurve withRoom(SpeedCurve curve);

// By place, with room between the points, and no speed beyond the limits.
SpeedCurve repaired(SpeedCurve curve);

}  // namespace kortavo::timeline
