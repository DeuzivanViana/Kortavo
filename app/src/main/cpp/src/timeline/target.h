// Something that moves in a video, such as a face, and layers that go along with it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "base/time.h"
#include "timeline/motion_path.h"

namespace kortavo::timeline {

enum class ClipId : uint32_t;
enum class TargetId : uint32_t { None = 0 };

// Where something is, from the middle: in heights of the picture, or of the canvas.
struct Spot {
    float x = 0, y = 0;
    float size = 1, turn = 0;  // times what it was at first, and degrees
    bool seen = true;          // false: it is hidden or outside, and this is where it was last

    bool operator==(const Spot&) const = default;
};

struct TargetPath {
    Micros from = 0, step = kSecond / 30;  // of the spots, in the file
    std::vector<Spot> spots;

    Micros end() const { return from + step * static_cast<Micros>(spots.empty() ? 0 : spots.size() - 1); }
    bool operator==(const TargetPath&) const = default;
};
constexpr Micros kShortestStep = kSecond / 240;

// It belongs to a file, so every clip of that file has it, and any number of layers can be pinned to it.
struct Target {
    TargetId id = TargetId::None;
    std::string name;
    float width = 0.2f, height = 0.2f;  // of the box around it at size 1, in heights of the picture
    Shared<TargetPath> path;

    bool operator==(const Target&) const = default;
};

// What a layer takes from a target. Its own numbers stay what they are and say where it is while the target is at
// `from`; so it can still be moved and animated.
struct Pin {
    TargetId target = TargetId::None;
    ClipId clip{};  // which clip shows it, when there are more
    Spot from;      // on the canvas
    bool place = true, size = false, turn = false;
    bool hides = false;  // while the target is not seen
    float calm = 0.2f;   // how much of small, quick movements is left out, to 1

    explicit operator bool() const { return target != TargetId::None; }
    bool operator==(const Pin&) const = default;
};

// What a pin does to a layer at one moment.
struct Carry {
    float fromX = 0, fromY = 0, toX = 0, toY = 0;
    float scale = 1, turn = 0;  // times, and degrees
    bool moves = false, hidden = false;

    struct Place {
        float x, y;
    };
    // Where something at this place of the layer's own goes.
    Place carried(float x, float y) const;
    // The way on the canvas as a way of the layer's own.
    Place undone(float x, float y) const;
    // The layer's own place for one on the canvas.
    Place own(float x, float y) const;
};
Carry carryOf(const Pin& pin, const Spot& now);

}  // namespace kortavo::timeline
