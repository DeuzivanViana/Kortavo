// Things with a body, as triangles. The largest side is 1 long, the middle is at 0, and the directions are those of the
// canvas: x to the right, y down, z away from who looks.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace kortavo::model {

using Vector = std::array<float, 3>;

struct Vertex {
    Vector place{}, normal{};
    float u = 0, v = 0;  // in the picture, from its top left corner

    bool operator==(const Vertex&) const = default;
};

// Triangles with one color or picture.
struct Part {
    uint32_t first = 0, count = 0;  // in `corners`
    std::array<float, 4> color{1, 1, 1, 1};
    int picture = -1;
    float shine = 0.4f;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> corners;  // three for each triangle
    std::vector<Part> parts;
    std::vector<std::string> pictures;  // files such as PNG and JPEG, as they were in the model
    std::array<float, 3> size{1, 1, 1};

    size_t triangles() const { return corners.size() / 3; }
};

constexpr size_t kMostTriangles = 1'000'000;

// Moves it to the middle and makes the largest side 1. False when there is nothing with a size.
bool fit(Mesh& mesh);
// For all triangles, when a file has no normals: sharp edges where triangles share no vertex.
void addNormals(Mesh& mesh);

}  // namespace kortavo::model
