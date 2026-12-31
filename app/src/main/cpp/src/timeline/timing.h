// When an effect hits: all the time, so many times a second, with the marks of the project, or at moments of its own.
#pragma once

#include <span>
#include <vector>

#include "base/time.h"

namespace kortavo::timeline {

enum class Rhythm { Always, Speed, Marks, Points };

constexpr float kSlowestRate = 0.1f, kFastestRate = 12;  // hits in a second
constexpr float kShortestHit = 0.05f, kLongestHit = 2;   // seconds
constexpr float kMostShift = 0.5f;                       // seconds
constexpr int kMostSkipped = 16;
constexpr size_t kMostPoints = 500;

struct Timing {
    Rhythm by = Rhythm::Always;
    float rate = 2;       // of Speed, and of Marks when the project has none
    int every = 1;        // of Marks: only each second, third...
    float lasts = 0.4f;   // seconds until a hit has faded
    float shift = 0;      // seconds later, or earlier below 0
    std::vector<Micros> points;  // of Points, in order; times in the clip

    bool operator==(const Timing&) const = default;
};

// Where a moment is between two hits.
struct Hit {
    float strength = 1;  // 1 when it comes, then less and less
    float since = -1;    // seconds since it came; below 0: there is no rhythm
    int count = 0;       // which one it is
};

// `local` is the moment in the clip, `from` where in the clip the effect begins, and `start` where the clip lies among the marks.
Hit hitAt(const Timing& timing, std::span<const Micros> marks, Micros local, Micros from, Micros start);

// Sets a point, or takes away the one within `reach`.
void togglePoint(Timing& timing, Micros local, Micros reach);
// After `by` was cut off the start of its clip, or added when below 0. A hit that has not faded yet goes on.
void movePoints(Timing& timing, Micros by);
void dropPointsAfter(Timing& timing, Micros local);
// What a file may say, made into what it may be.
void repair(Timing& timing);

}  // namespace kortavo::timeline
