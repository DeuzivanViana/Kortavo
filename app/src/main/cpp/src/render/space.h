// Where things are when there is depth, and what is before what. x goes to the right, y down and z away from who looks,
// all in canvas heights.
#pragma once

#include <array>
#include <vector>

#include "base/color.h"
#include "timeline/clip.h"
#include "timeline/slant.h"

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
    Vector undone(const Vector& to) const;     // only turned, back to where it came from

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
    Vector eye() const;  // where in the scene it is
    bool isTurned() const { return matrix.direction({1, 1, 1}) != Vector{1, 1, 1}; }
};
View viewAt(const timeline::CameraContent& camera, Micros time);

// Degrees, as those of a camera or of a layer.
struct Aim {
    float up = 0, aside = 0;
};
// How the camera has to look from where it is to see this place of the scene in the middle.
Aim aimAt(const timeline::CameraContent& camera, Micros time, const Vector& place);
struct Turned {
    float rotation = 0, tiltX = 0, tiltY = 0;
};
Turned turnsOf(const Matrix& body);  // those of placementOf() that make it
// How a layer has to be turned to be seen straight.
Turned facing(const View& view);

// Where a layer is for the eye.
struct Placement {
    Matrix body;          // from its own middle
    bool isFlat = true;   // and not a body
    float x = 0, y = 0;   // its middle on the canvas
    float closeness = 1;  // how much larger or smaller than it says; 0 behind the eye

    Vector middle() const { return body.place({}); }
    float rotation() const;  // on the canvas, without the tilts
};
// Turned like a layer without depth is: first the tilts, then around the middle.
Placement placementOf(const View& view, float x, float y, float z, float rotation, float tiltX, float tiltY, bool isFlat);

// What of a layer goes where on the screen of OpenGL, from places x, y and z around its middle: without depth, as
// kQuadVertex in gl/shaders.cpp does it, and with the rows and columns of a slant.
Matrix onCanvas(float x, float y, float rotation, float tiltX, float tiltY, float aspect);
Matrix slanted(const timeline::Slant& slant);

// How a place on the screen is seen back into the layer: from `eye` along ahead + x * across + y * down, x and y from -1 to 1.
struct Sight {
    Vector eye, across, down, ahead;
};
// `toScreen`: from the layer to the screen, as above or with a camera.
Sight sightOf(const Matrix& toScreen);

// Whether `a` has to be drawn before `b`, so that `b` lies over it.
bool liesBehind(const Placement& a, const Placement& b);

}  // namespace kortavo::render
