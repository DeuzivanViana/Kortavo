#include "model/mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace kortavo::model {

bool fit(Mesh& mesh) {
    constexpr float kMost = std::numeric_limits<float>::max();
    Vector least{kMost, kMost, kMost}, most{-kMost, -kMost, -kMost};
    for (const uint32_t corner : mesh.corners) {
        const Vector& place = mesh.vertices[corner].place;
        for (size_t i = 0; i < 3; i++) {
            if (!std::isfinite(place[i])) return false;
            least[i] = std::min(least[i], place[i]);
            most[i] = std::max(most[i], place[i]);
        }
    }
    float side = 0;
    for (size_t i = 0; i < 3 && !mesh.corners.empty(); i++) side = std::max(side, most[i] - least[i]);
    if (!(side > 0) || !std::isfinite(side)) return false;
    for (size_t i = 0; i < 3; i++) mesh.size[i] = (most[i] - least[i]) / side;
    for (Vertex& vertex : mesh.vertices) {
        for (size_t i = 0; i < 3; i++) vertex.place[i] = (vertex.place[i] - (least[i] + most[i]) / 2) / side;
    }
    return true;
}

float shown(double light) { return static_cast<float>(std::pow(std::clamp(light, 0.0, 1.0), 1 / 2.2)); }

void addNormals(Mesh& mesh) {
    for (Vertex& vertex : mesh.vertices) vertex.normal = {};
    for (size_t i = 0; i + 2 < mesh.corners.size(); i += 3) {
        const Vector &a = mesh.vertices[mesh.corners[i]].place, &b = mesh.vertices[mesh.corners[i + 1]].place, &c = mesh.vertices[mesh.corners[i + 2]].place;
        const Vector p{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, q{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        // As long as the triangle is large, so large ones count more.
        const Vector across{p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]};
        for (size_t corner = i; corner < i + 3; corner++) {
            for (size_t axis = 0; axis < 3; axis++) mesh.vertices[mesh.corners[corner]].normal[axis] += across[axis];
        }
    }
    for (Vertex& vertex : mesh.vertices) {
        Vector& n = vertex.normal;
        const float length = std::hypot(n[0], n[1], n[2]);
        if (length > 0) n = {n[0] / length, n[1] / length, n[2] / length};
        else n = {0, 0, -1};
    }
}

}  // namespace kortavo::model
