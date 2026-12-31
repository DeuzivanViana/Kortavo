#include "edit/masks.h"

#include <cmath>
#include <initializer_list>
#include <numbers>

namespace kortavo::edit {
namespace {

using timeline::Contour;
using timeline::MaskShape;
using timeline::Node;

constexpr float kRound = 0.5522847f;  // of the radius: handles this long make a quarter of a circle

struct Corner {
    float x, y;
    float inX = 0, inY = 0, outX = 0, outY = 0;
};

// The same forms as in the shader of the layers, at size 1.
Contour contourOf(std::initializer_list<Corner> corners) {
    Contour contour;
    for (const Corner& corner : corners) {
        Node node;
        node.x = corner.x;
        node.y = corner.y;
        node.inX = corner.inX;
        node.inY = corner.inY;
        node.outX = corner.outX;
        node.outY = corner.outY;
        node.smooth = corner.inX * corner.outX + corner.inY * corner.outY < 0;
        contour.nodes.push_back(node);
    }
    return contour;
}

Contour circle() { return contourOf({{0, -1, -kRound, 0, kRound, 0}, {1, 0, 0, -kRound, 0, kRound}, {0, 1, kRound, 0, -kRound, 0}, {-1, 0, 0, kRound, 0, -kRound}}); }

Contour box() { return contourOf({{-1.2f, -0.8f}, {1.2f, -0.8f}, {1.2f, 0.8f}, {-1.2f, 0.8f}}); }

// Two half circles on a square that stands on its corner.
Contour heart() {
    constexpr float kSize = 1.05f, kTip = 0.55f, kQuarter = kSize / 2, kHandle = kSize / 4 * kRound;
    return contourOf({{0, kTip - kSize, -kHandle, -kHandle, kHandle, -kHandle},
                      {kQuarter, kTip - kSize, -kHandle, -kHandle, kHandle, kHandle},
                      {kQuarter, kTip - kSize / 2, kHandle, -kHandle},
                      {0, kTip},
                      {-kQuarter, kTip - kSize / 2, 0, 0, -kHandle, -kHandle},
                      {-kQuarter, kTip - kSize, -kHandle, kHandle, kHandle, -kHandle}});
}

Contour star() {
    Contour contour;
    for (int i = 0; i < 10; i++) {
        const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 5, radius = i % 2 == 0 ? 0.95f : 0.42f;
        Node node;
        node.x = std::sin(angle) * radius;
        node.y = -std::cos(angle) * radius;
        contour.nodes.push_back(node);
    }
    return contour;
}

}  // namespace

void freeMask(timeline::MaskOf<timeline::Animated>& mask) {
    if (mask.path.empty()) {
        switch (mask.shape) {
            case MaskShape::Circle: mask.path = {circle()}; break;
            case MaskShape::Heart: mask.path = {heart()}; break;
            case MaskShape::Star: mask.path = {star()}; break;
            default: mask.path = {box()}; break;
        }
    }
    mask.shape = MaskShape::Free;
}

}  // namespace kortavo::edit
