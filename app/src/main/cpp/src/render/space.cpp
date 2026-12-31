#include "render/space.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kortavo::render {
namespace {

constexpr float kSame = 0.0005f;  // canvas heights
constexpr float kEdgeOn = 0.01f;

float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180; }
float degrees(float radians) { return radians * 180 / std::numbers::pi_v<float>; }

// Turns the axis `from` towards the axis `to`.
Matrix turned(size_t from, size_t to, float degrees) {
    Matrix matrix;
    const float c = std::cos(radians(degrees)), s = std::sin(radians(degrees));
    matrix.numbers[from * 4 + from] = matrix.numbers[to * 4 + to] = c;
    matrix.numbers[from * 4 + to] = s;
    matrix.numbers[to * 4 + from] = -s;
    return matrix;
}

float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// How far from the plane of a flat layer a place is; the sign tells the side.
float sideOf(const Placement& flat, const Vector& place) {
    const Vector middle = flat.middle();
    return dot(flat.body.direction({0, 0, 1}), {place[0] - middle[0], place[1] - middle[1], place[2] - middle[2]});
}

// 1: the eye is on the same side of the plane, -1: on the other, 0: nobody can say.
int withTheEye(const Placement& flat, const Placement& other) {
    const float eye = sideOf(flat, {}), there = sideOf(flat, other.middle());
    if (std::fabs(eye) < kEdgeOn || std::fabs(there) < kSame) return 0;
    return (eye > 0) == (there > 0) ? 1 : -1;
}

// From the scene to the end of the arm, before the camera turns there.
Matrix armOf(const timeline::CameraContent& camera, Micros time) {
    return moved(0, 0, kEye - camera.z.at(time)) * turned(1, 2, camera.orbitX.at(time)) * turned(2, 0, camera.orbitY.at(time)) *
           moved(-camera.x.at(time), -camera.y.at(time), -camera.depth.at(time));
}

}  // namespace

Vector Matrix::direction(const Vector& v) const {
    Vector to{};
    for (size_t row = 0; row < 3; row++) to[row] = numbers[row] * v[0] + numbers[4 + row] * v[1] + numbers[8 + row] * v[2];
    return to;
}

Vector Matrix::undone(const Vector& v) const {
    Vector to{};
    for (size_t column = 0; column < 3; column++) to[column] = numbers[column * 4] * v[0] + numbers[column * 4 + 1] * v[1] + numbers[column * 4 + 2] * v[2];
    return to;
}

Vector Matrix::place(const Vector& v) const {
    const Vector to = direction(v);
    return {to[0] + numbers[12], to[1] + numbers[13], to[2] + numbers[14]};
}

Matrix operator*(const Matrix& after, const Matrix& first) {
    Matrix product;
    for (size_t column = 0; column < 4; column++) {
        for (size_t row = 0; row < 4; row++) {
            float sum = 0;
            for (size_t i = 0; i < 4; i++) sum += after.numbers[i * 4 + row] * first.numbers[column * 4 + i];
            product.numbers[column * 4 + row] = sum;
        }
    }
    return product;
}

Matrix moved(float x, float y, float z) {
    Matrix matrix;
    matrix.numbers[12] = x;
    matrix.numbers[13] = y;
    matrix.numbers[14] = z;
    return matrix;
}

Matrix View::lensMatrix(float aspect) const {
    Matrix matrix;
    const float reach = 2 * kEye * lens;
    matrix.numbers = {reach / aspect, 0, 0, 0, 0, reach, 0, 0, 0, 0, (kFarthest + kNearest) / (kFarthest - kNearest), 1, 0, 0, -2 * kFarthest * kNearest / (kFarthest - kNearest), 0};
    return matrix;
}

Vector View::eye() const { return matrix.undone({-matrix.numbers[12], -matrix.numbers[13], -matrix.numbers[14]}); }

View viewAt(const timeline::CameraContent& camera, Micros time) {
    View view;
    view.matrix = turned(0, 1, camera.roll.at(time)) * turned(2, 1, camera.lookX.at(time)) * turned(0, 2, camera.lookY.at(time)) * armOf(camera, time);
    view.lens = std::clamp(camera.lens.at(time), 0.05f, 50.0f);
    view.focus = camera.focus.at(time);
    view.soften = std::max(camera.soften.at(time), 0.0f);
    view.fog = std::max(camera.fog.at(time), 0.0f);
    view.fogColor = camera.fogColor;
    const float aside = radians(camera.lightTurn.at(time)), above = radians(camera.lightHeight.at(time));
    view.light = view.matrix.direction({std::sin(aside) * std::cos(above), -std::sin(above), -std::cos(aside) * std::cos(above)});
    view.ambience = std::clamp(camera.ambience.at(time), 0.0f, 1.0f);
    return view;
}

Aim aimAt(const timeline::CameraContent& camera, Micros time, const Vector& place) {
    const Vector to = armOf(camera, time).place(place);
    const float ahead = std::hypot(to[0], to[2]);
    if (std::hypot(ahead, to[1]) < kNearest) return {camera.lookX.at(time), camera.lookY.at(time)};  // it is there
    return {degrees(std::atan2(-to[1], ahead)), degrees(std::atan2(to[0], to[2]))};
}

Turned turnsOf(const Matrix& body) {
    const auto at = [&body](size_t row, size_t column) { return body.numbers[column * 4 + row]; };
    const float sine = std::clamp(at(2, 1), -1.0f, 1.0f);
    // On its edge two of the turns are the same one.
    if (std::fabs(sine) > 0.9999f) return {degrees(std::atan2(at(1, 0), at(0, 0))), degrees(std::asin(sine)), 0};
    return {degrees(std::atan2(-at(0, 1), at(1, 1))), degrees(std::asin(sine)), degrees(std::atan2(at(2, 0), at(2, 2)))};
}

Matrix onCanvas(float x, float y, float rotation, float tiltX, float tiltY, float aspect) {
    const float sineX = std::sin(radians(tiltX)), cosineX = std::cos(radians(tiltX)), sineY = std::sin(radians(tiltY)), cosineY = std::cos(radians(tiltY));
    const float sine = std::sin(radians(rotation)), cosine = std::cos(radians(rotation));
    // How each axis of the layer goes across, down and into the depth.
    const Vector axes[] = {{cosineY, 0, sineY}, {0, cosineX, sineX}, {-sineY, -sineX, cosineX * cosineY}};
    Matrix matrix;
    const auto put = [&](size_t column, float across, float down, float far) {
        matrix.numbers[column * 4] = 2 * across / aspect;
        matrix.numbers[column * 4 + 1] = 2 * down;
        matrix.numbers[column * 4 + 2] = 0;
        matrix.numbers[column * 4 + 3] = far;
    };
    for (size_t i = 0; i < 3; i++) {
        const float far = axes[i][2] / kEye;
        put(i, x * far + axes[i][0] * cosine - axes[i][1] * sine, y * far + axes[i][0] * sine + axes[i][1] * cosine, far);
    }
    put(3, x, y, 1);
    return matrix;
}

Matrix slanted(const timeline::Slant& slant) {
    Matrix matrix;
    matrix.numbers[0] = 1 + slant.x * slant.y;
    matrix.numbers[1] = slant.y;
    matrix.numbers[4] = slant.x;
    return matrix;
}

Sight sightOf(const Matrix& toScreen) {
    // Of the four rows the third says nothing: it is only for what hides what.
    const auto row = [&](size_t number) { return Vector{toScreen.numbers[number], toScreen.numbers[4 + number], toScreen.numbers[8 + number]}; };
    const auto cross = [](const Vector& a, const Vector& b) { return Vector{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const Vector across = row(0), down = row(1), far = row(3);
    Sight sight{{}, cross(down, far), cross(far, across), cross(across, down)};
    const float volume = dot(across, sight.across), whole = std::fabs(volume) < 1e-9f ? 0 : 1 / volume;
    for (Vector* way : {&sight.across, &sight.down, &sight.ahead}) {
        for (float& number : *way) number *= whole;
    }
    for (size_t i = 0; i < 3; i++) sight.eye[i] = -(sight.across[i] * toScreen.numbers[12] + sight.down[i] * toScreen.numbers[13] + sight.ahead[i] * toScreen.numbers[15]);
    return sight;
}

Turned facing(const View& view) {
    Matrix back;  // from the eye to the scene, without the place
    for (size_t row = 0; row < 3; row++) {
        for (size_t column = 0; column < 3; column++) back.numbers[column * 4 + row] = view.matrix.numbers[row * 4 + column];
    }
    return turnsOf(back);
}

float Placement::rotation() const { return turnsOf(body).rotation; }

Placement placementOf(const View& view, float x, float y, float z, float rotation, float tiltX, float tiltY, bool isFlat) {
    Placement placement;
    placement.body = view.matrix * moved(x, y, z) * turned(0, 1, rotation) * turned(1, 2, tiltX) * turned(0, 2, tiltY);
    placement.isFlat = isFlat;
    const Vector middle = placement.middle();
    if (middle[2] <= kNearest) {
        placement.closeness = 0;
        return placement;
    }
    placement.closeness = kEye * view.lens / middle[2];
    placement.x = middle[0] * placement.closeness;
    placement.y = middle[1] * placement.closeness;
    return placement;
}

bool liesBehind(const Placement& a, const Placement& b) {
    if (!a.isFlat && !b.isFlat) return a.middle()[2] > b.middle()[2] + kSame;
    if (b.isFlat) {
        if (const int side = withTheEye(b, a); side != 0) return side < 0;
    }
    if (a.isFlat) {
        if (const int side = withTheEye(a, b); side != 0) return side > 0;
    }
    return false;
}

}  // namespace kortavo::render
