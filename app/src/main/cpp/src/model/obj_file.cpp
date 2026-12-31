#include <array>
#include <charconv>
#include <cstdint>
#include <map>
#include <tuple>

#include "base/text.h"
#include "model/materials.h"
#include "model/model_file.h"
#include "model/words.h"

namespace kortavo::model {
namespace {

// Counted from 1, or from the end when it is under 0. -1 when there is none like it.
int64_t placeOf(std::string_view word, size_t count) {
    int64_t number = 0;
    if (std::from_chars(word.data(), word.data() + word.size(), number).ec != std::errc()) return -1;
    const int64_t place = number < 0 ? static_cast<int64_t>(count) + number : number - 1;
    return place >= 0 && place < static_cast<int64_t>(count) ? place : -1;
}

struct Point {
    Vector place{};
    std::array<uint8_t, 4> tint{255, 255, 255, 255};
};

// Some programs write a color behind each place.
Point pointOf(std::string_view line) {
    const float x = numberOf(wordOf(line)), y = numberOf(wordOf(line)), z = numberOf(wordOf(line));
    Point point{{x, -y, -z}};  // their y goes up and their z to who looks
    const std::string_view red = wordOf(line), green = wordOf(line), blue = wordOf(line);
    if (blue.empty()) return point;
    size_t i = 0;
    for (const std::string_view word : {red, green, blue}) {
        const float part = numberOf(word);
        point.tint[i++] = static_cast<uint8_t>(std::clamp(part > 0 ? part : 0.0f, 0.0f, 1.0f) * 255 + 0.5f);
    }
    return point;
}

}  // namespace

Status readObj(std::string_view file, Mesh& mesh, const Bundle& others) {
    std::vector<Point> places;
    std::vector<Vector> normals;
    std::vector<std::array<float, 2>> pictures;
    std::map<std::array<int64_t, 3>, uint32_t> known;
    Materials materials;
    std::string missing;
    bool allNormals = true;
    // Files go from one material to another and back: what has the same one is drawn at once.
    struct Group {
        Part look;
        std::vector<uint32_t> corners;
    };
    std::map<std::string, Group, std::less<>> groups;
    Group* group = &groups[""];
    size_t triangles = 0;
    while (!file.empty()) {
        std::string_view line = lineOf(file);
        const std::string_view kind = wordOf(line);
        if (kind == "v") {
            places.push_back(pointOf(line));
        } else if (kind == "vn") {
            normals.push_back(pointOf(line).place);
        } else if (kind == "mtllib") {
            if (const auto library = others.find(restOf(line))) readMaterials(*library, others, mesh, materials);
            else missing = restOf(line);
        } else if (kind == "usemtl") {
            // The file may have another name than the model says.
            if (materials.empty()) {
                for (const std::string& name : others.namesWith(".mtl")) readMaterials(others.find(name).value_or(""), others, mesh, materials);
            }
            const std::string name(restOf(line));
            const auto [slot, isNew] = groups.try_emplace(name);
            group = &slot->second;
            if (const auto found = materials.find(name); isNew && found != materials.end()) group->look = found->second;
        } else if (kind == "vt") {
            const float u = numberOf(wordOf(line)), v = numberOf(wordOf(line));
            pictures.push_back({u, 1 - v});
        } else if (kind == "f") {
            std::vector<uint32_t> corners;
            for (std::string_view word = wordOf(line); !word.empty(); word = wordOf(line)) {
                const size_t first = std::min(word.find('/'), word.size()), second = std::min(word.find('/', std::min(first + 1, word.size())), word.size());
                const auto between = [&word](size_t from, size_t to) { return from < to ? word.substr(from, to - from) : std::string_view(); };
                const std::array<int64_t, 3> wanted{placeOf(word.substr(0, first), places.size()), placeOf(between(first + 1, second), pictures.size()),
                                                    placeOf(between(second + 1, word.size()), normals.size())};
                if (wanted[0] < 0) return Status::failure("This OBJ file is damaged");
                const auto [slot, isNew] = known.try_emplace(wanted, static_cast<uint32_t>(mesh.vertices.size()));
                if (isNew) {
                    const Point& point = places[static_cast<size_t>(wanted[0])];
                    Vertex vertex{.place = point.place, .tint = point.tint};
                    if (wanted[1] >= 0) std::tie(vertex.u, vertex.v) = std::tuple(pictures[static_cast<size_t>(wanted[1])][0], pictures[static_cast<size_t>(wanted[1])][1]);
                    if (wanted[2] >= 0) vertex.normal = normals[static_cast<size_t>(wanted[2])];
                    else allNormals = false;
                    mesh.vertices.push_back(vertex);
                }
                corners.push_back(slot->second);
            }
            for (size_t i = 2; i < corners.size(); i++) group->corners.insert(group->corners.end(), {corners[0], corners[i - 1], corners[i]});
            triangles += corners.size() < 3 ? 0 : corners.size() - 2;
            if (triangles > kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");
        }
    }
    Part guessed;
    const bool isGuessed = mesh.pictures.empty() && guessMaps(others, mesh, guessed);
    for (auto& [name, one] : groups) {
        if (one.corners.empty()) continue;
        Part look = isGuessed ? guessed : one.look;
        look.first = static_cast<uint32_t>(mesh.corners.size());
        look.count = static_cast<uint32_t>(one.corners.size());
        mesh.corners.insert(mesh.corners.end(), one.corners.begin(), one.corners.end());
        mesh.parts.push_back(look);
    }
    if (!allNormals) addNormals(mesh);
    if (materials.empty() && !isGuessed && !missing.empty()) mesh.missing.push_back(validUtf8(missing));
    return Status::success();
}

}  // namespace kortavo::model
