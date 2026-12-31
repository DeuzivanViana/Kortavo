#include "edit/layer_snapping.h"

#include <cmath>

namespace kortavo::edit {
namespace {

constexpr float kAsNear = 0.0001f;

}  // namespace

std::vector<float> linesFor(float canvas, std::span<const Extent> others, bool thirds) {
    std::vector<float> lines{0, -canvas / 2, canvas / 2};
    if (thirds) lines.insert(lines.end(), {-canvas / 6, canvas / 6});
    for (const Extent& other : others) lines.insert(lines.end(), {other.middle, other.middle - other.half, other.middle + other.half});
    return lines;
}

Snap snapped(const Extent& layer, std::span<const float> lines, float reach) {
    Snap best;
    float nearest = reach;
    for (const float part : {0.0f, -layer.half, layer.half}) {
        for (const float line : lines) {
            const float by = line - (layer.middle + part);
            if (std::fabs(by) > nearest - (best.line ? kAsNear : 0)) continue;
            nearest = std::fabs(by);
            best = {by, line};
        }
    }
    return best;
}

}  // namespace kortavo::edit
