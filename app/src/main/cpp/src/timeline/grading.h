// What a colorist does to a picture: a table of colors out of a file, curves, and each hue by itself.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "timeline/animated.h"

namespace kortavo::timeline {

enum class AssetId : uint32_t;  // clip.h

// How light becomes other light, both from 0 to 1. In order, and never straight above each other.
struct TonePoint {
    float x = 0, y = 0;

    bool operator==(const TonePoint&) const = default;
};
using ToneCurve = std::vector<TonePoint>;  // empty: everything stays as it is
constexpr size_t kMostTonePoints = 12;
constexpr float kLeastToneStep = 0.01f;  // from one point to the next

// Smooth through all points, and never higher or lower than those around a place. Level before the first and after the last.
float toneAt(const ToneCurve& curve, float x);

// The first works on what the one of each color made.
enum class ToneOf { All, Red, Green, Blue };
using ToneCurves = std::array<ToneCurve, 4>;

// Every one from -1 to 1; 0 changes nothing.
template <typename Number>
struct HueShiftOf {
    Number hue = 0, saturation = 0, lightness = 0;

    bool operator==(const HueShiftOf&) const = default;
};
using HueShift = HueShiftOf<float>;

// Red, orange, yellow, green, aqua, blue, purple, magenta: where on the wheel each is, in degrees.
constexpr std::array<float, 8> kHues{0, 30, 60, 120, 180, 240, 275, 315};

template <typename Number>
struct GradingOf {
    AssetId lut{};  // the file with the table of colors; it works first, on the colors as they were filmed
    Number lutAmount = 1;
    ToneCurves curves;
    std::array<HueShiftOf<Number>, kHues.size()> hues;

    bool operator==(const GradingOf&) const = default;
};
using Grading = GradingOf<float>;

Grading at(const GradingOf<Animated>& grading, Micros time);
// What is done to colors of this hue, in degrees: between two of the eight, some of both.
HueShift shiftAt(const Grading& grading, float hue);

}  // namespace kortavo::timeline
