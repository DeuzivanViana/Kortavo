#include <cstdlib>
#include <cstring>

#include "model/model_file.h"

namespace kortavo::model {
namespace {

constexpr size_t kHead = 84, kTriangle = 50;  // bytes of a file of numbers

// Their z goes up.
Vector turned(float x, float y, float z) { return {x, -z, y}; }

void add(Mesh& mesh, const Vector& place) {
    mesh.corners.push_back(static_cast<uint32_t>(mesh.vertices.size()));
    mesh.vertices.push_back({place, {}, 0, 0});
}

}  // namespace

Status readStl(std::string_view file, Mesh& mesh) {
    uint32_t count = 0;
    if (file.size() >= kHead) std::memcpy(&count, file.data() + kHead - 4, 4);
    if (file.size() >= kHead && count <= (file.size() - kHead) / kTriangle && count > 0) {
        if (count > kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");
        for (size_t i = 0; i < count; i++) {
            float numbers[12];  // a normal, which many programs leave empty, and the corners
            std::memcpy(numbers, file.data() + kHead + i * kTriangle, sizeof numbers);
            for (size_t corner = 1; corner < 4; corner++) add(mesh, turned(numbers[corner * 3], numbers[corner * 3 + 1], numbers[corner * 3 + 2]));
        }
    } else {
        // Written out: only the lines with corners matter.
        constexpr std::string_view kCorner = "vertex";
        for (size_t at = file.find(kCorner); at != std::string_view::npos; at = file.find(kCorner, at + 1)) {
            const std::string line(file.substr(at + kCorner.size(), 120));
            const char* text = line.c_str();
            float numbers[3];
            for (float& number : numbers) {
                char* end = nullptr;
                number = std::strtof(text, &end);
                if (end == text) return Status::failure("This STL file is damaged");
                text = end;
            }
            add(mesh, turned(numbers[0], numbers[1], numbers[2]));
            if (mesh.triangles() > kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");
        }
        mesh.corners.resize(mesh.corners.size() / 3 * 3);
    }
    if (mesh.corners.empty()) return Status::failure("This STL file is damaged");
    addNormals(mesh);
    mesh.parts = {{.first = 0, .count = static_cast<uint32_t>(mesh.corners.size())}};
    return Status::success();
}

}  // namespace kortavo::model
