#include <array>
#include <charconv>
#include <cstdlib>
#include <map>
#include <tuple>

#include "model/model_file.h"

namespace kortavo::model {
namespace {

// The words of a line, one after the other.
std::string_view wordOf(std::string_view& line) {
    const size_t begin = std::min(line.find_first_not_of(" \t\r"), line.size());
    const size_t end = std::min(line.find_first_of(" \t\r", begin), line.size());
    const std::string_view word = line.substr(begin, end - begin);
    line.remove_prefix(end);
    return word;
}

// The C++ library of Android reads no floats from text without a copy.
float numberOf(std::string_view word) { return std::strtof(std::string(word.substr(0, 40)).c_str(), nullptr); }

// Counted from 1, or from the end when it is under 0. -1 when there is none like it.
int64_t placeOf(std::string_view word, size_t count) {
    int64_t number = 0;
    if (std::from_chars(word.data(), word.data() + word.size(), number).ec != std::errc()) return -1;
    const int64_t place = number < 0 ? static_cast<int64_t>(count) + number : number - 1;
    return place >= 0 && place < static_cast<int64_t>(count) ? place : -1;
}

}  // namespace

Status readObj(std::string_view file, Mesh& mesh) {
    std::vector<Vector> places, normals;
    std::vector<std::array<float, 2>> pictures;
    std::map<std::array<int64_t, 3>, uint32_t> known;
    bool allNormals = true;
    while (!file.empty()) {
        const size_t end = std::min(file.find('\n'), file.size());
        std::string_view line = file.substr(0, end);
        file.remove_prefix(std::min(end + 1, file.size()));
        const std::string_view kind = wordOf(line);
        if (kind == "v" || kind == "vn") {
            // Their y goes up and their z to who looks.
            const float x = numberOf(wordOf(line)), y = numberOf(wordOf(line)), z = numberOf(wordOf(line));
            (kind == "v" ? places : normals).push_back({x, -y, -z});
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
                    Vertex vertex{places[static_cast<size_t>(wanted[0])], {}, 0, 0};
                    if (wanted[1] >= 0) std::tie(vertex.u, vertex.v) = std::tuple(pictures[static_cast<size_t>(wanted[1])][0], pictures[static_cast<size_t>(wanted[1])][1]);
                    if (wanted[2] >= 0) vertex.normal = normals[static_cast<size_t>(wanted[2])];
                    else allNormals = false;
                    mesh.vertices.push_back(vertex);
                }
                corners.push_back(slot->second);
            }
            for (size_t i = 2; i < corners.size(); i++) mesh.corners.insert(mesh.corners.end(), {corners[0], corners[i - 1], corners[i]});
            if (mesh.triangles() > kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");
        }
    }
    if (!allNormals) addNormals(mesh);
    mesh.parts = {{.first = 0, .count = static_cast<uint32_t>(mesh.corners.size())}};
    return Status::success();
}

}  // namespace kortavo::model
