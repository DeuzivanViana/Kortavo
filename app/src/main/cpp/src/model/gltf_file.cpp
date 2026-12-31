#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>

#include "base/text.h"
#include "model/model_file.h"

namespace kortavo::model {
namespace {

using Json = nlohmann::json;
using Matrix = std::array<double, 16>;  // columns first, as in the file

constexpr Matrix kStill{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
constexpr uint32_t kJsonPiece = 0x4E4F534A, kDataPiece = 0x004E4942;
constexpr int kDeepest = 64;
constexpr size_t kMostNodes = 20'000, kMostPictures = 128;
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

// Of three rows by three columns; under 0 it turns the inside out.
double sideOf(const Matrix& m) { return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]); }

int digitOf(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// "my%20car.png" as "my car.png".
std::string unescaped(std::string_view address) {
    std::string text;
    for (size_t i = 0; i < address.size(); i++) {
        const int high = address[i] == '%' && i + 2 < address.size() ? digitOf(address[i + 1]) : -1, low = high < 0 ? -1 : digitOf(address[i + 2]);
        text += low < 0 ? address[i] : static_cast<char>(high * 16 + low);
        if (low >= 0) i += 2;
    }
    return text;
}

// Bytes written as letters, four for every three. Ends at what is none.
std::string fromBase64(std::string_view text) {
    constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::array<int8_t, 256> values;
    values.fill(-1);
    for (size_t i = 0; i < kLetters.size(); i++) values[static_cast<uint8_t>(kLetters[i])] = static_cast<int8_t>(i);
    std::string bytes;
    bytes.reserve(text.size() / 4 * 3);
    uint32_t held = 0;
    int bits = 0;
    for (const char c : text) {
        const int value = values[static_cast<uint8_t>(c)];
        if (value < 0) break;
        held = held << 6 | static_cast<uint32_t>(value);
        if ((bits += 6) < 8) continue;
        bits -= 8;
        bytes += static_cast<char>(held >> bits & 0xFF);
    }
    return bytes;
}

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
    // `data`: what a GLB file brings behind the text.
    Reader(const Json& json, std::string_view data, const Bundle& others, Mesh& mesh) : json_(json), others_(others), mesh_(mesh) { data_.push_back(data); }

    Status read() {
        if (Status status = gatherData(); !status.ok()) return status;
        for (const Json& needed : member(json_, "extensionsRequired")) {
            if (needed.is_string() && needed.get<std::string>().find("draco") != std::string::npos) return Status::failure("This 3D file is compressed with Draco: save it without");
            if (needed.is_string() && needed.get<std::string>().find("meshopt") != std::string::npos) return Status::failure("This 3D file is compressed with meshopt: save it without");
        }
        const Json &scenes = member(json_, "scenes"), &chosen = member(json_, "scene");
        const Json& scene = entry(scenes, chosen.is_number_unsigned() ? chosen : Json(0u));
        for (const Json& node : member(scene, "nodes")) {
            if (Status status = walk(node, kStill, 0); !status.ok()) return status;
        }
        return mesh_.corners.empty() ? Status::failure("There is nothing to see in this 3D file") : Status::success();
    }

private:
    Status gatherData() {
        const Json& buffers = member(json_, "buffers");
        for (size_t i = 0; buffers.is_array() && i < buffers.size(); i++) {
            const Json& address = member(buffers[i], "uri");
            if (!address.is_string()) {
                if (i > 0) data_.emplace_back();
                continue;
            }
            std::string name;
            std::optional<std::string> file = fileAt(address.get<std::string>(), name);
            if (!file) return Status::failure("\"" + name + "\" is missing: choose it together with the model, or a ZIP file with everything");
            const std::string& kept = kept_.emplace_back(std::move(*file));
            if (i == 0) data_[0] = kept;
            else data_.push_back(kept);
        }
        return Status::success();
    }

    // What an address in the file leads to: written in the address itself, or another file.
    std::optional<std::string> fileAt(const std::string& address, std::string& name) const {
        if (address.starts_with("data:")) {
            const size_t begin = address.find(";base64,");
            return begin == std::string::npos ? std::nullopt : std::optional(fromBase64(std::string_view(address).substr(begin + 8)));
        }
        name = validUtf8(unescaped(address));
        return others_.find(name);
    }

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
        const double buffer = numberOf(member(view, "buffer"), 0);
        if (!(buffer >= 0 && buffer < static_cast<double>(data_.size()))) return {};
        const std::string_view data = data_[static_cast<size_t>(buffer)];
        const auto all = static_cast<double>(data.size());
        if (!(from >= 0 && length > 0 && from <= all && length <= all - from)) return {};
        return data.substr(static_cast<size_t>(from), static_cast<size_t>(length));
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
        if (!places || places->kind != 5126) return Status::failure("This 3D file is damaged, or packed in a way that cannot be read");
        Sheet sheet;
        Part look = lookOf(member(piece, "material"), sheet);
        auto normals = numbersAt(member(attributes, "NORMAL"), 3), pictures = numbersAt(member(attributes, sheet.name.c_str()), 2), tints = numbersAt(member(attributes, "COLOR_0"), 3);
        if (tints && tints->count < places->count) tints.reset();
        if (normals && normals->count < places->count) normals.reset();
        if (pictures && pictures->count < places->count) pictures.reset();
        std::optional<Numbers> corners;
        if (!member(piece, "indices").is_null() && !(corners = numbersAt(member(piece, "indices"), 1))) return Status::failure("This 3D file is damaged");
        const size_t count = (corners ? corners->count : places->count) / 3 * 3;
        if (mesh_.triangles() + count / 3 > kMostTriangles || mesh_.vertices.size() + places->count > 3 * kMostTriangles) return Status::failure("This 3D file has too many triangles for a phone");

        Mesh part;
        part.vertices.reserve(places->count);
        for (size_t i = 0; i < places->count; i++) {
            Vertex vertex{.place = turned(here, *places, i, 1)};
            if (normals) vertex.normal = turned(here, *normals, i, 0);
            if (pictures) {
                const double u = pictures->part(i, 0), v = pictures->part(i, 1);
                vertex.u = static_cast<float>(sheet.across[0] * u + sheet.across[1] * v + sheet.across[2]);
                vertex.v = static_cast<float>(sheet.down[0] * u + sheet.down[1] * v + sheet.down[2]);
            }
            for (int c = 0; tints && c < tints->width; c++) {
                const double value = std::clamp(tints->part(i, c), 0.0, 1.0);
                vertex.tint[static_cast<size_t>(c)] = static_cast<uint8_t>(std::lround((c < 3 ? shown(value) : value) * 255));
            }
            part.vertices.push_back(vertex);
        }
        for (size_t i = 0; i < count; i++) {
            const double corner = corners ? corners->at(i, 0) : static_cast<double>(i);
            if (!(corner >= 0 && corner < static_cast<double>(places->count))) return Status::failure("This 3D file is damaged");
            part.corners.push_back(static_cast<uint32_t>(corner));
        }
        if (sideOf(here) < 0) {
            for (size_t i = 0; i < count; i += 3) std::swap(part.corners[i + 1], part.corners[i + 2]);
        }
        if (!normals) addNormals(part);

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

    // Which places in the pictures a material uses, and how it moves them.
    struct Sheet {
        std::string name = "TEXCOORD_0";
        std::array<double, 3> across{1, 0, 0}, down{0, 1, 0};
    };

    static int sheetOf(const Json& use) {
        const Json& moved = member(member(member(use, "extensions"), "KHR_texture_transform"), "texCoord");
        return static_cast<int>(std::clamp(numberOf(moved.is_number() ? moved : member(use, "texCoord"), 0), 0.0, 9.0));
    }

    static Sheet sheetFrom(const Json& use) {
        Sheet sheet{.name = "TEXCOORD_" + std::to_string(sheetOf(use))};
        const Json& change = member(member(use, "extensions"), "KHR_texture_transform");
        const auto size = numbersOf<2>(member(change, "scale"), {1, 1}), move = numbersOf<2>(member(change, "offset"), {0, 0});
        const double turn = numberOf(member(change, "rotation"), 0);
        sheet.across = {std::cos(turn) * size[0], std::sin(turn) * size[1], move[0]};
        sheet.down = {-std::sin(turn) * size[0], std::cos(turn) * size[1], move[1]};
        return sheet;
    }

    Part lookOf(const Json& place, Sheet& sheet) {
        Part look;
        look.isPhysical = true;
        look.isTwoSided = false;
        const Json &material = entry(member(json_, "materials"), place), &more = member(material, "extensions");
        // An older way to say it, which many models still have.
        const Json& older = member(more, "KHR_materials_pbrSpecularGlossiness");
        const bool isOlder = older.is_object();
        const Json &surface = isOlder ? older : member(material, "pbrMetallicRoughness"), &picture = member(surface, isOlder ? "diffuseTexture" : "baseColorTexture");
        const Json &both = member(surface, "metallicRoughnessTexture"), &bumps = member(material, "normalTexture"), &shade = member(material, "occlusionTexture"), &glow = member(material, "emissiveTexture");

        // A corner has one place for all pictures here: that of the first one there is.
        const Json* first = nullptr;
        for (const Json* use : {&picture, &bumps, &both, &glow, &shade}) {
            if (first == nullptr && use->is_object()) first = use;
        }
        if (first != nullptr) sheet = sheetFrom(*first);
        const auto take = [&](Map which, const Json& use, int channel) {
            if (use.is_object() && sheetOf(use) == sheetOf(*first)) look.map(which) = {pictureOf(member(use, "index")), channel};
        };
        take(Map::Color, picture, 0);
        take(Map::Normal, bumps, 0);
        take(Map::Roughness, both, 1);
        take(Map::Metal, both, 2);
        take(Map::Occlusion, shade, 0);
        take(Map::Glow, glow, 0);

        const auto part = [](const Json& number, double otherwise) { return static_cast<float>(std::clamp(numberOf(number, otherwise), 0.0, 1.0)); };
        const auto color = numbersOf<4>(member(surface, isOlder ? "diffuseFactor" : "baseColorFactor"), {1, 1, 1, 1});
        for (size_t i = 0; i < 3; i++) look.color[i] = shown(color[i]);
        look.roughness = isOlder ? 1 - part(member(surface, "glossinessFactor"), 1) : part(member(surface, "roughnessFactor"), 1);
        look.metal = isOlder || !material.is_object() ? 0 : part(member(surface, "metallicFactor"), 1);
        look.shine = 1 - look.roughness;
        look.relief = static_cast<float>(std::clamp(numberOf(member(bumps, "scale"), 1), -8.0, 8.0));
        look.occlusion = part(member(shade, "strength"), 1);
        const auto light = numbersOf<3>(member(material, "emissiveFactor"), {0, 0, 0});
        const double strength = std::clamp(numberOf(member(member(more, "KHR_materials_emissive_strength"), "emissiveStrength"), 1), 0.0, 100.0);
        for (size_t i = 0; i < 3; i++) look.glow[i] = static_cast<float>(std::clamp(light[i], 0.0, 1.0) * strength);
        look.isUnlit = member(more, "KHR_materials_unlit").is_object();
        look.isTwoSided = member(material, "doubleSided") == true;

        const Json& mode = member(material, "alphaMode");
        if (mode == "MASK") look.cutoff = std::max(part(member(material, "alphaCutoff"), 0.5), 0.004f);
        look.isSeeThrough = mode == "BLEND";
        look.color[3] = mode == "BLEND" || mode == "MASK" ? static_cast<float>(std::clamp(color[3], 0.0, 1.0)) : 1;
        // Light does not break in glass here, but one sees through it.
        if (const float clear = part(member(member(more, "KHR_materials_transmission"), "transmissionFactor"), 0); clear > 0) {
            look.isSeeThrough = true;
            look.color[3] *= 1 - 0.8f * clear;
        }
        return look;
    }

    int pictureOf(const Json& texture) {
        const Json& entryOfTexture = entry(member(json_, "textures"), texture);
        const Json &plain = member(entryOfTexture, "source"), &webp = member(member(member(entryOfTexture, "extensions"), "EXT_texture_webp"), "source");
        const Json& source = plain.is_number_unsigned() ? plain : webp;
        if (!source.is_number_unsigned()) return -1;
        const auto [slot, isNew] = taken_.try_emplace(source.get<uint64_t>(), -1);
        if (!isNew || mesh_.pictures.size() >= kMostPictures) return slot->second;
        const Json &image = entry(member(json_, "images"), source), &address = member(image, "uri"), &name = member(image, "name");
        if (!image.is_object()) return -1;
        Picture picture{name.is_string() ? validUtf8(name.get<std::string>()) : "Picture " + std::to_string(source.get<uint64_t>() + 1), ""};
        if (address.is_string()) {
            std::string own;
            picture.file = fileAt(address.get<std::string>(), own).value_or("");
            if (!own.empty()) picture.name = own;
        } else {
            size_t step = 0;
            picture.file = viewOf(member(image, "bufferView"), step);
        }
        mesh_.pictures.push_back(std::move(picture));
        return slot->second = static_cast<int>(mesh_.pictures.size()) - 1;
    }

    const Json& json_;
    const Bundle& others_;
    Mesh& mesh_;
    std::vector<std::string_view> data_;  // one for each buffer
    std::deque<std::string> kept_;        // those that came from elsewhere
    std::map<uint64_t, int> taken_;       // pictures of the file, and where they are in the mesh
    size_t nodes_ = 0;
};

}  // namespace

Status readGltf(std::string_view file, Mesh& mesh, const Bundle& others) {
    constexpr size_t kHead = 12, kPieceHead = 8;
    std::string_view text = file, data;
    if (file.starts_with("glTF")) {
        if (file.size() < kHead + kPieceHead) return Status::failure("This GLB file is cut off");
        if (wordAt(file, 4) != 2) return Status::failure("This GLB file is of a version that cannot be read");
        text = {};
        for (size_t at = kHead; at + kPieceHead <= file.size();) {
            const size_t length = wordAt(file, at);
            const uint32_t kind = wordAt(file, at + 4);
            at += kPieceHead;
            if (length > file.size() - at) return Status::failure("This GLB file is cut off");
            if (kind == kJsonPiece && text.empty()) text = file.substr(at, length);
            if (kind == kDataPiece && data.empty()) data = file.substr(at, length);
            at += (length + 3) / 4 * 4;
        }
    }
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object()) return Status::failure("This 3D file is damaged");
    return Reader(json, data, others, mesh).read();
}

}  // namespace kortavo::model
