// Reads 3D files: GLB (glTF in one file), OBJ and STL, which are told apart by what is in them and the name.
#pragma once

#include <string>
#include <string_view>

#include "base/status.h"
#include "model/mesh.h"

namespace kortavo::model {

constexpr int64_t kLargestFile = 200 << 20;  // bytes

bool isModelName(std::string_view name);
Status load(const std::string& path, Mesh& mesh);

// By its kind. The files can be from anybody: nothing in them is taken for granted.
Status readGlb(std::string_view file, Mesh& mesh);
Status readObj(std::string_view file, Mesh& mesh);
Status readStl(std::string_view file, Mesh& mesh);

}  // namespace kortavo::model
