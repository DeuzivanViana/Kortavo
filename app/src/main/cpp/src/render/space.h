// Where things are when there is depth, and what is before what. x goes to the right, y down and z away from who looks,
// all in canvas heights.
#pragma once

#include <array>
#include <vector>

#include "base/color.h"
#include "timeline/clip.h"

namespace kortavo::render {

using Vector = std::array<float, 3>;

// Where everybody looks from without a camera: a layer at depth 0 is then as large as it says.
constexpr float kEye = 1.5f;
constexpr float kNearest = 0.02f, kFarthest = 200;  // what the camera sees

// Four rows by four columns, a column after the other, as OpenGL takes them.
struct Matrix {
    std::array<float, 16> numbers{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    Vector place(const Vector& at) const;      // moved and turned
    Vector direction(const Vector& to) const;  // only turned

    bool operator==(const Matrix&) const = default;
};
Matrix operator*(const Matrix& after, const Matrix& first);
Matrix moved(float x, float y, float z);

// The camera in one moment.
struct View {
    Matrix matrix = moved(0, 0, kEye);  // from the scene to the eye
    float lens = 1;
    float focus = kEye, soften = 0;
    float fog = 0;
    Color fogColor;
    Vector light{0, 0, -1};  // where it comes from, for the eye
    float ambience = 1;

    // From the eye to the screen of OpenGL, for a canvas of this shape.
    Matrix lensMatrix(float aspect) const;
};
View viewAt(const timeline::CameraContent& camera, Micros time);

// Where a layer is for the eye.
struct Placement {
    Matrix body;          // from its own middle
    bool isFlat = true;   // and not a body
    float x = 0, y = 0;   // its middle on the canvas
    float closeness = 1;  // how much larger or smaller than it says; 0 behind the eye

    Vector middle() const { return body.place({}); }
};
// Turned like a layer without depth is: first the tilts, then around the middle.
Placement placementOf(const View& view, float x, float y, float z, float rotation, float tiltX, float tiltY, bool isFlat);

// Whether `a` has to be drawn before `b`, so that `b` lies over it.
bool liesBehind(const Placement& a, const Placement& b);

}  // namespace kortavo::render
