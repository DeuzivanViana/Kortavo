#include "model/model_file.h"

#include <cmath>
#include <cstring>

#include "base/files.h"
#include "base/inflate.h"
#include "base/zip.h"
#include "check.h"
#include "fakes.h"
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

std::string fromHex(std::string_view digits) {
    std::string bytes;
    for (size_t i = 0; i + 1 < digits.size(); i += 2) bytes += static_cast<char>(std::stoi(std::string(digits.substr(i, 2)), nullptr, 16));
    return bytes;
}

// model/car.obj, its car.mtl and textures/my car.png, and what a Mac adds. Made by Python's zipfile.
const std::string kZip = fromHex(
    "504b03041400000000000000215cd78e29220700000007000000180000005f5f4d41434f53582f6d6f64656c2f2e5f6361722e6f626a6e6f7468696e67504b03041400000008000000215c"
    "77cbfc7149000000600000000d0000006d6f64656c2f6361722e6f626acb2dc9c9c94c52c84ccfcb2f4a4d51c84bcc4dd5cb2dc9e12a53300041206d08a50d402caeb21208b704c133e42a"
    "2d4e05ea512848cccc2be14a5330d4375430d2375230d637e60200504b03041400000008000000215ca7a8897354000000620000000d0000006d6f64656c2f6361722e6d746ccb4b2dcf2d"
    "c9512848cccc2be1f24e51300041ae802205033d2353ae805c0543aedcc48278a08c6eb18221183a5bc5149794a6a5c5f8562a382716e915e4a583d53895e61628e826e502b59a2a240139"
    "c5602900504b03041400000000000000215ce94856660500000005000000190000006d6f64656c2f74657874757265732f6d79206361722e706e67636f6c6f72504b010214031400000000"
    "000000215cd78e292207000000070000001800000000000000000000008001000000005f5f4d41434f53582f6d6f64656c2f2e5f6361722e6f626a504b010214031400000008000000215c"
    "77cbfc7149000000600000000d000000000000000000000080013d0000006d6f64656c2f6361722e6f626a504b010214031400000008000000215ca7a8897354000000620000000d000000"
    "00000000000000008001b10000006d6f64656c2f6361722e6d746c504b010214031400000000000000215ce948566605000000050000001900000000000000000000008001300100006d6f"
    "64656c2f74657874757265732f6d79206361722e706e67504b05060000000004000400030100006c0100000000");
// The squares of 0 to 159 with spaces between them, packed by zlib with codes of their own.
const std::string kSquares = fromHex(
    "2552c901c030085ac511bce2b1ff6205fb696c8288a88a49ca8a95f89328c9954a19135315739c997805620101c61fce59094fe0910d5c26ce4979bef2baa4802b9c8dffc6fde07d81db22"
    "2f124dc160062a23a739c82d582559eeb16e5140514943914d520314ba528551b1eb8a87a678aa411932bc1835ef86af0b5c3023c04fd1501ee08b0473b04634aac5a06e2c14a4424b5255"
    "06f4654269163467b35bb6f114fd3c63c3c18ef1228f3dbf66b4b82bc52bb20c6e22a31e72abc15203bed6477390d1a829fd50b71b0a7aa16568fd38f44d721605cd3350bfec0308445009"
    "37d1e58edeac6896fac5a934b88080cd009b31cfcc8371d2472b5a6a4377fd9f74d0737fb4df9b93f0bda1dc7c22df0d88538be500d3ea7683b950c97886a3431ebe0123ec3cb1378cebee"
    "2b88a9c317adb43e9e4e72f6f1f7b2d65c5d0c9df1e959a5b63d9d7bcbb1d48f9ed18b2bfb726d2e88fd1b125c11a30fce64ac0bfdf17f4d9cbe7918ef236f8f9af8bcdc0cf2249dc7c690"
    "ff611e1f");

constexpr char kObj[] = "v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nusemtl a\nf 1/1 2/2 3/3\nusemtl b\nf 1/1 2/2 3/3\nusemtl a\nf 3/3 2/2 1/1\n";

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
    CHECK(readGltf(triangle(), mesh).ok());
    CHECK(mesh.vertices.size() >= 3 && mesh.parts.size() >= 1);
    CHECK(mesh.vertices[1].place[0] == 6 && mesh.vertices[2].place[1] == -1);
    CHECK(mesh.parts[0].color[0] == 1 && mesh.parts[0].color[1] == 0 && mesh.parts[0].shine == 0.5f);
}

TEST(damaged_models_are_refused) {
    Mesh mesh;
    CHECK(!readGltf(triangle("4"), mesh).ok());
    CHECK(!readGltf(triangle("4000000000"), mesh).ok());
    CHECK(!readGltf(triangle("-3"), mesh).ok());
    const std::string whole = triangle();
    for (size_t length = 0; length < whole.size(); length += 7) {
        Mesh cut;
        CHECK(!readGltf(whole.substr(0, length), cut).ok());
    }
    // Any byte wrong: it may be read or refused, and nothing else.
    for (size_t i = 0; i < whole.size(); i++) {
        for (const char wrong : {'\xFF', '9', '\0'}) {
            std::string file = whole;
            file[i] = wrong;
            Mesh read;
            (void)readGltf(file, read);
            for (const uint32_t corner : read.corners) CHECK(corner < read.vertices.size());
        }
    }
}

TEST(deflated_data_is_opened) {
    std::string squares;
    for (int i = 0; i < 160; i++) squares += (i > 0 ? " " : "") + std::to_string(i * i);
    CHECK(inflated(kSquares, squares.size()) == squares);
    CHECK(!inflated(kSquares, squares.size() - 1) && !inflated(kSquares, squares.size() + 1));
    CHECK(inflated(fromHex("010300fcff616263"), 3) == "abc");
    // Any byte wrong or missing: it may be read or refused, and nothing else.
    for (size_t i = 0; i < kSquares.size(); i++) {
        CHECK(!inflated(std::string_view(kSquares).substr(0, i), squares.size()));
        for (const char wrong : {'\xFF', '\x55', '\0'}) {
            std::string packed = kSquares;
            packed[i] = wrong;
            (void)inflated(packed, squares.size());
        }
    }
}

TEST(a_model_comes_out_of_a_zip_with_its_materials) {
    fakes::TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string path = (temp.path / "car.zip").string();
    CHECK(files::write(path, kZip).ok());
    Mesh mesh;
    CHECK(load(path, mesh).ok());
    CHECK_EQ(size_t{1}, mesh.parts.size());
    const Part& paint = mesh.parts.at(0);
    CHECK(paint.isPhysical && paint.roughness == 0.25f && paint.metal == 1);
    CHECK(paint.color[0] == 1);  // black under a picture means the picture
    CHECK_EQ(size_t{2}, mesh.pictures.size());
    CHECK(mesh.pictures.at(0).file == "color");  // by its name, wherever it was when the model was made
    CHECK(mesh.pictures.at(1).name == "bumps.png" && mesh.pictures.at(1).file.empty());
    CHECK(paint.map(Map::Color).picture == 0 && paint.map(Map::Normal).picture == 1 && paint.relief == 0.5f);
    // Wrong bytes do no harm.
    for (size_t i = 0; i < kZip.size(); i++) {
        std::string file = kZip;
        file[i] = static_cast<char>(file[i] ^ 0xFF);
        for (const ZipEntry& entry : zipEntries(file)) (void)unzipped(file, entry);
        CHECK(!isZip(file.substr(0, i)) || zipEntries(file.substr(0, i)).empty());
    }
}

TEST(what_an_obj_file_names_is_found) {
    const Bundle others({{"car.obj", kObj}, {"other.mtl", "newmtl a\nKd 1 0 0\nNs 0\nd 0.5\nnewmtl b\nKe 0 2 0\nmap_Ke lamp.tga\n"}, {"LAMP.TGA", "light"}});
    Mesh mesh;
    CHECK(readObj(others.model(), mesh, others).ok());
    CHECK_EQ(size_t{2}, mesh.parts.size());  // both pieces of the first material are one
    CHECK_EQ(6u, mesh.parts.at(0).count);
    CHECK(mesh.parts[0].isSeeThrough && mesh.parts[0].color[1] == 0 && mesh.parts[0].roughness == 1);
    CHECK(mesh.parts[1].glow[1] == 2 && mesh.pictures.at(0).file == "light");
    CHECK(mesh.vertices.at(0).tint[0] == 255 && mesh.vertices[0].tint[1] == 0 && mesh.vertices[1].tint[1] == 255);

    // Without materials, pictures say by their names what they are.
    const Bundle loose({{"car.obj", kObj}, {"Metal_car_BaseColor.png", "color"}, {"metal_car_normal.png", "bumps"}, {"metal_car_Roughness.jpg", "rough"}, {"metal_car_metallic.jpg", "metal"}});
    Mesh guessed;
    CHECK(readObj(loose.model(), guessed, loose).ok());
    const auto fileOf = [&guessed](Map map) { return guessed.pictures.at(static_cast<size_t>(guessed.parts.at(0).map(map).picture)).file; };
    CHECK(fileOf(Map::Color) == "color" && fileOf(Map::Normal) == "bumps" && fileOf(Map::Roughness) == "rough" && fileOf(Map::Metal) == "metal");

    Mesh alone;
    CHECK(readObj("mtllib car.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", alone).ok());
    CHECK_EQ(size_t{1}, alone.missing.size());
}

TEST(gltf_files_say_how_light_meets_them) {
    // The data is in the text itself, and the picture is another file with a space in its name.
    const std::string gltf = R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"scale":[-1,1,1]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":{"scale":[2,2],"offset":[0.5,0]}}},"metallicRoughnessTexture":{"index":0},"metallicFactor":0.5},
            "normalTexture":{"index":0,"scale":2},"occlusionTexture":{"index":0,"strength":0.5,"texCoord":1},"emissiveFactor":[1,0,0],"alphaMode":"MASK","doubleSided":true,
            "extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":3}}}],
        "textures":[{"source":0}],"images":[{"uri":"my%20car.png"}],
        "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":3},{"bufferView":0,"componentType":5126,"type":"VEC2","count":3}],
        "bufferViews":[{"buffer":0,"byteLength":36}],"buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}]})";
    const Bundle others({{"scene.gltf", gltf}, {"textures/My Car.png", "color"}});
    Mesh mesh;
    CHECK(readGltf(others.model(), mesh, others).ok());
    CHECK_EQ(size_t{1}, mesh.pictures.size());
    CHECK(mesh.pictures.at(0).file == "color");
    const Part& look = mesh.parts.at(0);
    CHECK(look.isPhysical && look.metal == 0.5f && look.roughness == 1 && look.relief == 2 && look.glow[0] == 3 && look.cutoff == 0.5f && look.isTwoSided);
    CHECK(look.map(Map::Roughness).channel == 1 && look.map(Map::Metal).channel == 2);
    CHECK(look.map(Map::Occlusion).picture == -1);  // it lies elsewhere on the body, which cannot be drawn
    CHECK(mesh.vertices.at(0).u == 0.5f && mesh.vertices[1].v == 2);
    CHECK(mesh.corners.at(1) == 2 && mesh.corners[2] == 1);  // mirrored, and still seen from outside
    Mesh bad;
    CHECK(!readGltf(R"({"buffers":[{"byteLength":36,"uri":"scene.bin"}]})", bad).ok());
}

TEST(files_chosen_together_are_one_model) {
    CHECK(roleOf("Car.GLB") == Role::Whole && roleOf("car.zip") == Role::Whole && roleOf("Clip 12") == Role::Whole);
    CHECK(roleOf("car.OBJ") == Role::Open && roleOf("car.gltf") == Role::Open && roleOf("car.mtl") == Role::Part);
}
