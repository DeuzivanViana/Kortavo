#include "model/model_file.h"

#include <cmath>
#include <cstring>

#include "check.h"
#include "model/forms.h"

using namespace kortavo;
using namespace kortavo::model;

namespace {

float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

std::string glb(const std::string& json, const std::string& data) {
    const auto word = [](uint32_t number) { return std::string(reinterpret_cast<const char*>(&number), 4); };
    std::string text = json;
    while (text.size() % 4 != 0) text += ' ';
    const std::string pieces = word(static_cast<uint32_t>(text.size())) + "JSON" + text + word(static_cast<uint32_t>(data.size())) + std::string("BIN\0", 4) + data;
    return "glTF" + word(2) + word(static_cast<uint32_t>(12 + pieces.size())) + pieces;
}

std::string bytesOf(const std::vector<float>& numbers) { return {reinterpret_cast<const char*>(numbers.data()), numbers.size() * 4}; }

// A triangle that a node moves by 5, red and half rough.
std::string triangle(const std::string& count = "3") {
    return glb(R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"children":[1],"translation":[5,0,0]},{"mesh":0,"children":[0]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1],"roughnessFactor":0.5}}],
        "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":)" + count + R"(}],"bufferViews":[{"buffer":0,"byteLength":36}],"buffers":[{"byteLength":36}]})",
               bytesOf({0, 0, 0, 1, 0, 0, 0, 1, 0}));
}

}  // namespace

TEST(every_form_is_whole_and_looks_outward) {
    for (const FormEntry& entry : forms()) {
        const auto mesh = meshOf(entry.id);
        CHECK(mesh != nullptr && mesh->triangles() >= 6);
        if (!mesh) continue;
        float reach = 0, inward = 0;
        for (const Vertex& vertex : mesh->vertices) {
            for (const float side : vertex.place) reach = std::max(reach, std::fabs(side));
            CHECK(std::fabs(dot(vertex.normal, vertex.normal) - 1) < 0.01f);
            if (entry.id != "ring") inward = std::min(inward, dot(vertex.normal, vertex.place));
        }
        CHECK(std::fabs(reach - 0.5f) < 0.001f);
        CHECK(inward > -0.06f);
    }
    CHECK(meshOf("nothing") == nullptr);
}

TEST(obj_files_are_read) {
    Mesh mesh;
    CHECK(readObj("# a square\nv 0 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf 1/1 2/2 3/3 -1/-1\n", mesh).ok());
    CHECK_EQ(size_t{2}, mesh.triangles());
    CHECK_EQ(size_t{4}, mesh.vertices.size());
    CHECK(mesh.vertices[0].v == 1 && mesh.vertices[2].v == 0);  // their pictures begin at the bottom
    CHECK(mesh.vertices[0].normal[2] < -0.9f);                  // to who looks
    CHECK(fit(mesh) && mesh.vertices[0].place[1] > 0);
    Mesh bad;
    CHECK(!readObj("v 0 0 0\nf 1 2 9\n", bad).ok());
    CHECK(readObj("f\nf 1//\n", bad).ok() == false);
}

TEST(stl_files_are_read_in_both_ways) {
    Mesh written;
    CHECK(readStl("solid x\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1e0 0\nendloop\nendfacet\nendsolid", written).ok());
    CHECK_EQ(size_t{1}, written.triangles());
    std::string file(84, ' ');
    const uint32_t count = 1;
    std::memcpy(file.data() + 80, &count, 4);
    file += bytesOf({0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0}) + "  ";
    Mesh numbers;
    CHECK(readStl(file, numbers).ok());
    CHECK(numbers.vertices == written.vertices);
    Mesh bad;
    CHECK(!readStl(file.substr(0, 100), bad).ok());
    CHECK(!readStl("vertex a b c", bad).ok());
}

TEST(glb_files_are_read_with_nodes_and_colors) {
    Mesh mesh;
    CHECK(readGlb(triangle(), mesh).ok());
    CHECK(mesh.vertices.size() >= 3 && mesh.parts.size() >= 1);
    CHECK(mesh.vertices[1].place[0] == 6 && mesh.vertices[2].place[1] == -1);
    CHECK(mesh.parts[0].color[0] == 1 && mesh.parts[0].color[1] == 0 && mesh.parts[0].shine == 0.5f);
}

TEST(damaged_models_are_refused) {
    Mesh mesh;
    CHECK(!readGlb(triangle("4"), mesh).ok());
    CHECK(!readGlb(triangle("4000000000"), mesh).ok());
    CHECK(!readGlb(triangle("-3"), mesh).ok());
    const std::string whole = triangle();
    for (size_t length = 0; length < whole.size(); length += 7) {
        Mesh cut;
        CHECK(!readGlb(whole.substr(0, length), cut).ok());
    }
    // Any byte wrong: it may be read or refused, and nothing else.
    for (size_t i = 0; i < whole.size(); i++) {
        for (const char wrong : {'\xFF', '9', '\0'}) {
            std::string file = whole;
            file[i] = wrong;
            Mesh read;
            (void)readGlb(file, read);
            for (const uint32_t corner : read.corners) CHECK(corner < read.vertices.size());
        }
    }
    CHECK(isModelName("Car.GLB") && !isModelName("car.gltf.zip"));
}
