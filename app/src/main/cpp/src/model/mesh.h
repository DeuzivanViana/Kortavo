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
    std::array<uint8_t, 4> tint{255, 255, 255, 255};  // of this place alone, as the screen shows it

    bool operator==(const Vertex&) const = default;
};

// What pictures can say about a surface.
enum class Map { Color, Normal, Roughness, Metal, Occlusion, Glow };
constexpr size_t kMaps = 6;

struct MapUse {
    int picture = -1;  // in Mesh::pictures; none: the numbers of the part alone count
    int channel = 0;   // for one number, from red on: a file may put several in one picture
};

// Triangles of one material.
struct Part {
    uint32_t first = 0, count = 0;  // in `corners`
    std::array<float, 4> color{1, 1, 1, 1};
    std::array<MapUse, kMaps> maps{};
    float shine = 0.4f;  // when nothing more is known about it

    // How light meets it, when the file says so (PBR). The maps are multiplied with these numbers.
    bool isPhysical = false;
    float roughness = 1, metal = 0;
    float relief = 1, occlusion = 1;  // how much the maps of these count
    std::array<float, 3> glow{};      // of light, not as the screen shows it
    float cutoff = 0;                 // what the picture has less of than this is a hole
    bool isSeeThrough = false;
    bool isUnlit = false;
    bool isTwoSided = true;

    MapUse& map(Map which) { return maps[static_cast<size_t>(which)]; }
    const MapUse& map(Map which) const { return maps[static_cast<size_t>(which)]; }
};

struct Picture {
    std::string name;  // for people
    std::string file;  // such as PNG or JPEG, as it was in the model; empty when it was not there
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> corners;  // three for each triangle
    std::vector<Part> parts;
    std::vector<Picture> pictures;
    std::vector<std::string> missing;  // other files it needs to look as it should
    std::array<float, 3> size{1, 1, 1};

    size_t triangles() const { return corners.size() / 3; }
};

constexpr size_t kMostTriangles = 1'000'000;

// Moves it to the middle and makes the largest side 1. False when there is nothing with a size.
bool fit(Mesh& mesh);
// How bright a color of light is as the screen shows it, both from 0 to 1.
float shown(double light);
// For all triangles, when a file has no normals: sharp edges where triangles share no vertex.
void addNormals(Mesh& mesh);

}  // namespace kortavo::model
