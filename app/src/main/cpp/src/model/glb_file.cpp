#include <algorithm>
#include <cmath>
#include <cstring>
#include <nlohmann/json.hpp>
#include <optional>

#include "model/model_file.h"

namespace kortavo::model {
namespace {

using Json = nlohmann::json;
using Matrix = std::array<double, 16>;  // columns first, as in the file

constexpr Matrix kStill{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
constexpr uint32_t kJsonPiece = 0x4E4F534A, kDataPiece = 0x004E4942;
constexpr int kDeepest = 64;
constexpr size_t kMostNodes = 20'000, kMostPictures = 64;
constexpr int kTriangles = 4;

uint32_t wordAt(std::string_view file, size_t at) {
    uint32_t word = 0;
    std::memcpy(&word, file.data() + at, 4);
    return word;
}

Matrix times(const Matrix& a, const Matrix& b) {
    Matrix product{};
    for (size_t column = 0; column < 4; column++) {
        for (size_t row = 0; row < 4; row++) {
            for (size_t i = 0; i < 4; i++) product[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
        }
    }
    return product;
}

const Json& member(const Json& json, const char* name) {
    static const Json kNothing;
    if (!json.is_object()) return kNothing;
    const auto found = json.find(name);
    return found == json.end() ? kNothing : *found;
}

double numberOf(const Json& json, double otherwise) { return json.is_number() ? json.get<double>() : otherwise; }

// Something in a list by its place there; empty when there is none.
const Json& entry(const Json& list, const Json& place) {
    static const Json kNothing;
    if (!list.is_array() || !place.is_number_unsigned() || place.get<uint64_t>() >= list.size()) return kNothing;
    return list[place.get<size_t>()];
}

template <size_t count>
std::array<double, count> numbersOf(const Json& json, std::array<double, count> otherwise) {
    if (!json.is_array() || json.size() != count) return otherwise;
    for (size_t i = 0; i < count; i++) otherwise[i] = numberOf(json[i], otherwise[i]);
    return otherwise;
}

Matrix placeOf(const Json& node) {
    if (member(node, "matrix").is_array()) return numbersOf<16>(member(node, "matrix"), kStill);
    const auto move = numbersOf<3>(member(node, "translation"), {0, 0, 0}), size = numbersOf<3>(member(node, "scale"), {1, 1, 1});
    const auto [x, y, z, w] = numbersOf<4>(member(node, "rotation"), {0, 0, 0, 1});
    return {(1 - 2 * (y * y + z * z)) * size[0], 2 * (x * y + z * w) * size[0], 2 * (x * z - y * w) * size[0], 0,
            2 * (x * y - z * w) * size[1], (1 - 2 * (x * x + z * z)) * size[1], 2 * (y * z + x * w) * size[1], 0,
            2 * (x * z + y * w) * size[2], 2 * (y * z - x * w) * size[2], (1 - 2 * (x * x + y * y)) * size[2], 0,
            move[0], move[1], move[2], 1};
}

// Numbers in the data of the file, as an accessor describes them.
struct Numbers {
    std::string_view data;
    size_t count = 0, step = 0;
    int width = 0, kind = 0;

    double at(size_t i, int component) const {
        const char* const from = data.data() + i * step;
        const auto read = [&]<typename T>(T value, double whole) {
            std::memcpy(&value, from + static_cast<size_t>(component) * sizeof(T), sizeof(T));
            return static_cast<double>(value) / whole;
        };
        switch (kind) {
            case 5121: return read(uint8_t{}, 1);
            case 5123: return read(uint16_t{}, 1);
            case 5125: return read(uint32_t{}, 1);
            default: return read(float{}, 1);
        }
    }
    // Colors and places in pictures may be parts of the largest number instead.
    double part(size_t i, int component) const { return at(i, component) / (kind == 5121 ? 255.0 : kind == 5123 ? 65535.0 : 1.0); }
};

class Reader {
public:
    Reader(const Json& json, std::string_view data, Mesh& mesh) : json_(json), data_(data), mesh_(mesh) {}

    Status read() {
        for (const Json& needed : member(json_, "extensionsRequired")) {
            if (needed.is_string() && needed.get<std::string>().find("draco") != std::string::npos) return Status::failure("This GLB file is compressed with Draco: save it without");
        }
        const Json &scenes = member(json_, "scenes"), &chosen = member(json_, "scene");
        const Json& scene = entry(scenes, chosen.is_number_unsigned() ? chosen : Json(0u));
        for (const Json& node : member(scene, "nodes")) {
            if (Status status = walk(node, kStill, 0); !status.ok()) return status;
        }
        return mesh_.corners.empty() ? Status::failure("There is nothing to see in this 3D file") : Status::success();
    }

private:
    Status walk(const Json& place, const Matrix& parent, int depth) {
        const Json& node = entry(member(json_, "nodes"), place);
        // A node may name one above it, and the way would never end.
        if (!node.is_object() || depth > kDeepest || ++nodes_ > kMostNodes) return Status::success();
        const Matrix here = times(parent, placeOf(node));
        for (const Json& piece : member(entry(member(json_, "meshes"), member(node, "mesh")), "primitives")) {
            if (Status status = add(piece, here); !status.ok()) return status;
        }
        for (const Json& child : member(node, "children")) {
            if (Status status = walk(child, here, depth + 1); !status.ok()) return status;
        }
        return Status::success();
    }

    // The bytes a view of the data names; empty when they are not in the file.
    std::string_view viewOf(const Json& place, size_t& step) const {
        const Json& view = entry(member(json_, "bufferViews"), place);
        const double from = numberOf(member(view, "byteOffset"), 0), length = numberOf(member(view, "byteLength"), 0);
        step = static_cast<size_t>(std::clamp(numberOf(member(view, "byteStride"), 0), 0.0, 1024.0));
        const auto all = static_cast<double>(data_.size());
        if (numberOf(member(view, "buffer"), 0) != 0 || !(from >= 0 && length > 0 && from <= all && length <= all - from)) return {};
        return data_.substr(static_cast<size_t>(from), static_cast<size_t>(length));
    }

    std::optional<Numbers> numbersAt(const Json& place, int width) const {
        const Json& accessor = entry(member(json_, "accessors"), place);
        if (!accessor.is_object() || accessor.contains("sparse")) return std::nullopt;
        Numbers numbers;
        numbers.kind = static_cast<int>(std::clamp(numberOf(member(accessor, "componentType"), 0), 0.0, 9999.0));
        const size_t each = numbers.kind == 5121 ? 1 : numbers.kind == 5123 ? 2 : numbers.kind == 5125 || numbers.kind == 5126 ? 4 : 0;
        const Json& type = member(accessor, "type");
        numbers.width = !type.is_string() ? 0 : type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
        if (each == 0 || numbers.width < width) return std::nullopt;
        const std::string_view view = viewOf(member(accessor, "bufferView"), numbers.step);
        const double from = numberOf(member(accessor, "byteOffset"), 0), count = numberOf(member(accessor, "count"), 0);
        const size_t length = each * static_cast<size_t>(numbers.width);
        if (numbers.step == 0) numbers.step = length;
        if (!(from >= 0 && from <= static_cast<double>(view.size()) && count >= 1 && count <= 3.0 * kMostTriangles)) return std::nullopt;
        numbers.data = view.substr(static_cast<size_t>(from));
        numbers.count = static_cast<size_t>(count);
        if (numbers.step < length || numbers.data.size() < length || (numbers.data.size() - length) / numbers.step < numbers.count - 1) return std::nullopt;
        return numbers;
    }

    Status add(const Json& piece, const Matrix& here) {
        const Json& mode = member(piece, "mode");
        if (numberOf(mode, kTriangles) != kTriangles) return Status::success();  // lines and points
        const Json& attributes = member(piece, "attributes");
        const auto places = numbersAt(member(attributes, "POSITION"), 3);
        if (!places || places->kind != 5126) return Status::failure("This GLB file is damaged, or packed in a way that cannot be read");
        auto normals = numbersAt(member(attributes, "NORMAL"), 3), pictures = numbersAt(member(attributes, "TEXCOORD_0"), 2);
        if (normals && normals->count < places->count) normals.reset();
        if (pictures && pictures->count < places->count) pictures.reset();
        std::optional<Numbers> corners;
        if (!member(piece, "indices").is_null() && !(corners = numbersAt(member(piece, "indices"), 1))) return Status::failure("This GLB file is damaged");
        const size_t count = (corners ? corners->count : places->count) / 3 * 3;
        if (mesh_.triangles() + count / 3 > kMostTriangles || mesh_.vertices.size() + places->count > 3 * kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");

        Mesh part;
        part.vertices.reserve(places->count);
        for (size_t i = 0; i < places->count; i++) {
            Vertex vertex{turned(here, *places, i, 1), {}, 0, 0};
            if (normals) vertex.normal = turned(here, *normals, i, 0);
            if (pictures) {
                vertex.u = static_cast<float>(pictures->part(i, 0));
                vertex.v = static_cast<float>(pictures->part(i, 1));
            }
            part.vertices.push_back(vertex);
        }
        for (size_t i = 0; i < count; i++) {
            const double corner = corners ? corners->at(i, 0) : static_cast<double>(i);
            if (!(corner >= 0 && corner < static_cast<double>(places->count))) return Status::failure("This GLB file is damaged");
            part.corners.push_back(static_cast<uint32_t>(corner));
        }
        if (!normals) addNormals(part);

        Part look = lookOf(member(piece, "material"));
        look.first = static_cast<uint32_t>(mesh_.corners.size());
        look.count = static_cast<uint32_t>(count);
        const auto first = static_cast<uint32_t>(mesh_.vertices.size());
        for (const uint32_t corner : part.corners) mesh_.corners.push_back(first + corner);
        mesh_.vertices.insert(mesh_.vertices.end(), part.vertices.begin(), part.vertices.end());
        mesh_.parts.push_back(look);
        return Status::success();
    }

    // Where a node puts it, in the directions of the canvas: their y goes up and their z to who looks.
    static Vector turned(const Matrix& here, const Numbers& numbers, size_t i, double moved) {
        const double x = numbers.at(i, 0), y = numbers.at(i, 1), z = numbers.at(i, 2);
        std::array<double, 3> to{};
        for (size_t row = 0; row < 3; row++) to[row] = here[row] * x + here[4 + row] * y + here[8 + row] * z + here[12 + row] * moved;
        if (moved == 0) {
            const double length = std::hypot(to[0], to[1], to[2]);
            if (length > 0) to = {to[0] / length, to[1] / length, to[2] / length};
        }
        return {static_cast<float>(to[0]), static_cast<float>(-to[1]), static_cast<float>(-to[2])};
    }

    Part lookOf(const Json& place) {
        Part look;
        const Json &material = entry(member(json_, "materials"), place), &surface = member(material, "pbrMetallicRoughness");
        const auto color = numbersOf<4>(member(surface, "baseColorFactor"), {1, 1, 1, 1});
        // Theirs count light, ours are as the screen shows them.
        for (size_t i = 0; i < 3; i++) look.color[i] = static_cast<float>(std::pow(std::clamp(color[i], 0.0, 1.0), 1 / 2.2));
        look.color[3] = member(material, "alphaMode") == "BLEND" ? static_cast<float>(std::clamp(color[3], 0.0, 1.0)) : 1;
        look.shine = static_cast<float>(1 - std::clamp(numberOf(member(surface, "roughnessFactor"), 0.6), 0.0, 1.0));
        look.picture = pictureOf(member(member(surface, "baseColorTexture"), "index"));
        return look;
    }

    int pictureOf(const Json& texture) {
        const Json& source = member(entry(member(json_, "textures"), texture), "source");
        const Json& view = member(entry(member(json_, "images"), source), "bufferView");
        if (!view.is_number_unsigned()) return -1;
        const auto number = view.get<uint64_t>();
        for (size_t i = 0; i < taken_.size(); i++) {
            if (taken_[i] == number) return static_cast<int>(i);
        }
        size_t step = 0;
        const std::string_view file = viewOf(view, step);
        if (file.empty() || taken_.size() >= kMostPictures) return -1;
        taken_.push_back(number);
        mesh_.pictures.emplace_back(file);
        return static_cast<int>(taken_.size()) - 1;
    }

    const Json& json_;
    std::string_view data_;
    Mesh& mesh_;
    std::vector<uint64_t> taken_;  // the views of the pictures
    size_t nodes_ = 0;
};

}  // namespace

Status readGlb(std::string_view file, Mesh& mesh) {
    constexpr size_t kHead = 12, kPieceHead = 8;
    if (file.size() < kHead + kPieceHead || !file.starts_with("glTF")) return Status::failure("This is not a GLB file");
    if (wordAt(file, 4) != 2) return Status::failure("This GLB file is of a version that cannot be read");
    std::string_view text, data;
    for (size_t at = kHead; at + kPieceHead <= file.size();) {
        const size_t length = wordAt(file, at);
        const uint32_t kind = wordAt(file, at + 4);
        at += kPieceHead;
        if (length > file.size() - at) return Status::failure("This GLB file is cut off");
        if (kind == kJsonPiece && text.empty()) text = file.substr(at, length);
        if (kind == kDataPiece && data.empty()) data = file.substr(at, length);
        at += (length + 3) / 4 * 4;
    }
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object()) return Status::failure("This GLB file is damaged");
    return Reader(json, data, mesh).read();
}

}  // namespace kortavo::model
