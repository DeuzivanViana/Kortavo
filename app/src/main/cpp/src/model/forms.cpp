#include "model/forms.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <numbers>

namespace kortavo::model {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr int kAround = 64, kDown = 32;  // pieces of what is round

Vector plus(const Vector& a, const Vector& b, float much = 1) { return {a[0] + b[0] * much, a[1] + b[1] * much, a[2] + b[2] * much}; }

// A flat face with its corners in order around it, each with a corner of the picture.
void face(Mesh& mesh, std::initializer_list<Vertex> corners) {
    const auto first = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), corners);
    for (uint32_t i = 2; i < corners.size(); i++) mesh.corners.insert(mesh.corners.end(), {first, first + i - 1, first + i});
}

// A net of rows and columns: `at` gives a vertex for each crossing, with both from 0 to 1.
template <typename At>
void net(Mesh& mesh, int columns, int rows, At at) {
    const auto first = static_cast<uint32_t>(mesh.vertices.size()), wide = static_cast<uint32_t>(columns + 1);
    for (int y = 0; y <= rows; y++) {
        for (int x = 0; x <= columns; x++) mesh.vertices.push_back(at(static_cast<float>(x) / static_cast<float>(columns), static_cast<float>(y) / static_cast<float>(rows)));
    }
    for (uint32_t y = 0; y < static_cast<uint32_t>(rows); y++) {
        for (uint32_t x = 0; x < static_cast<uint32_t>(columns); x++) {
            const uint32_t a = first + y * wide + x;
            mesh.corners.insert(mesh.corners.end(), {a, a + 1, a + wide, a + 1, a + wide + 1, a + wide});
        }
    }
}

void box(Mesh& mesh, Vector half) {
    // To the right and down on each face, as seen from outside.
    struct Side {
        Vector out, right, down;
    };
    constexpr Side kSides[] = {{{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}, {{0, 0, 1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                               {{-1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}}};
    for (const Side& side : kSides) {
        const auto corner = [&](float u, float v) {
            Vector place = plus(plus(side.out, side.right, u * 2 - 1), side.down, v * 2 - 1);
            for (size_t i = 0; i < 3; i++) place[i] *= half[i];
            return Vertex{place, side.out, u, v};
        };
        face(mesh, {corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 1)});
    }
}

void ball(Mesh& mesh) {
    net(mesh, kAround, kDown, [](float u, float v) {
        const float around = (u * 2 - 1) * kPi, down = v * kPi;
        const Vector out{std::sin(down) * std::sin(around), -std::cos(down), -std::sin(down) * std::cos(around)};
        return Vertex{{out[0] / 2, out[1] / 2, out[2] / 2}, out, u, v};
    });
}

// The round side from a circle of radius `top` to one of `bottom`, and the flat ends.
void roll(Mesh& mesh, float top, float bottom) {
    const float slope = bottom - top;
    net(mesh, kAround, 1, [&](float u, float v) {
        const float around = (u * 2 - 1) * kPi, radius = top + slope * v, length = std::hypot(1.0f, slope);
        return Vertex{{radius * std::sin(around), v - 0.5f, -radius * std::cos(around)}, {std::sin(around) / length, -slope / length, -std::cos(around) / length}, u, v};
    });
    for (const auto& [radius, y] : {std::pair{top, -0.5f}, std::pair{bottom, 0.5f}}) {
        if (radius <= 0) continue;
        const float out = y < 0 ? -1.0f : 1.0f;
        net(mesh, kAround, 1, [&](float u, float v) {
            const float around = u * 2 * kPi, x = std::sin(around) * v, z = std::cos(around) * v;
            return Vertex{{x * radius, y, z * radius}, {0, out, 0}, 0.5f + x / 2, 0.5f + z * out / 2};
        });
    }
}

void ring(Mesh& mesh) {
    constexpr float kThick = 0.14f, kFar = 0.5f - kThick;
    net(mesh, kAround, kDown, [](float u, float v) {
        const float around = u * 2 * kPi, through = v * 2 * kPi;
        const Vector out{std::cos(through) * std::cos(around), std::cos(through) * std::sin(around), std::sin(through)};
        return Vertex{{kFar * std::cos(around) + kThick * out[0], kFar * std::sin(around) + kThick * out[1], kThick * out[2]}, out, u, v};
    });
}

// Flat triangles from a tip to each edge of a square around the middle.
void tent(Mesh& mesh, float tip, float base, float half) {
    constexpr Vector kCorners[] = {{-1, 0, -1}, {1, 0, -1}, {1, 0, 1}, {-1, 0, 1}};
    const float high = std::fabs(base - tip), length = std::hypot(high, half), up = tip < base ? -1.0f : 1.0f;
    for (size_t i = 0; i < 4; i++) {
        const Vector &a = kCorners[i], &b = kCorners[(i + 1) % 4];
        const Vector normal{(a[0] + b[0]) / 2 * high / length, up * half / length, (a[2] + b[2]) / 2 * high / length};
        face(mesh, {{{0, tip, 0}, normal, 0.5f, 0}, {{b[0] * half, base, b[2] * half}, normal, 1, 1}, {{a[0] * half, base, a[2] * half}, normal, 0, 1}});
    }
}

constexpr FormEntry kForms[] = {
    {"cube", "Cube", [](Mesh& mesh) { box(mesh, {0.5f, 0.5f, 0.5f}); }},
    {"ball", "Ball", ball},
    {"cylinder", "Cylinder", [](Mesh& mesh) { roll(mesh, 0.4f, 0.4f); }},
    {"cone", "Cone", [](Mesh& mesh) { roll(mesh, 0, 0.5f); }},
    {"pyramid", "Pyramid", [](Mesh& mesh) {
         tent(mesh, -0.45f, 0.45f, 0.5f);
         face(mesh, {{{-0.5f, 0.45f, -0.5f}, {0, 1, 0}, 0, 0}, {{0.5f, 0.45f, -0.5f}, {0, 1, 0}, 1, 0}, {{0.5f, 0.45f, 0.5f}, {0, 1, 0}, 1, 1}, {{-0.5f, 0.45f, 0.5f}, {0, 1, 0}, 0, 1}});
     }},
    {"ring", "Ring", ring},
    {"gem", "Gem", [](Mesh& mesh) {
         tent(mesh, -0.3f, -0.05f, 0.4f);
         tent(mesh, 0.5f, -0.05f, 0.4f);
     }},
    {"tile", "Tile", [](Mesh& mesh) { box(mesh, {0.5f, 0.5f, 0.04f}); }},
};

}  // namespace

std::span<const FormEntry> forms() { return kForms; }

const FormEntry* findForm(std::string_view id) {
    const auto found = std::find_if(std::begin(kForms), std::end(kForms), [id](const FormEntry& entry) { return entry.id == id; });
    return found == std::end(kForms) ? nullptr : found;
}

std::shared_ptr<const Mesh> meshOf(std::string_view id) {
    static std::mutex mutex;
    static std::map<std::string_view, std::shared_ptr<const Mesh>> made;
    const FormEntry* entry = findForm(id);
    if (entry == nullptr) return nullptr;
    const std::lock_guard lock(mutex);
    std::shared_ptr<const Mesh>& mesh = made[entry->id];
    if (!mesh) {
        Mesh built;
        entry->build(built);
        built.parts = {{.first = 0, .count = static_cast<uint32_t>(built.corners.size())}};
        fit(built);
        mesh = std::make_shared<const Mesh>(std::move(built));
    }
    return mesh;
}

}  // namespace kortavo::model
