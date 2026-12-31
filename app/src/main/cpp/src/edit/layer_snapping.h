// Lines a layer snaps to while a finger moves it: with its middle or one of its edges, on each axis alone.
#pragma once

#include <optional>
#include <span>
#include <vector>

namespace kortavo::edit {

// A layer on one axis, in canvas heights from the middle of the canvas.
struct Extent {
    float middle = 0, half = 0;
};

// The middle and the edges of the canvas, then those of the other layers; with `thirds`, the thirds of the canvas too.
std::vector<float> linesFor(float canvas, std::span<const Extent> others, bool thirds);

struct Snap {
    float by = 0;               // how far the layer goes on to lie on the line
    std::optional<float> line;  // none: nothing is within reach
};
// To the nearest line. When two are as near, the middle of the layer counts before its edges, and the first line before
// the others.
Snap snapped(const Extent& layer, std::span<const float> lines, float reach);

}  // namespace kortavo::edit
