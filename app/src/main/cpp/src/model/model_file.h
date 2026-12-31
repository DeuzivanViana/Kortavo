// Reads 3D files with their materials: glTF (GLB is it in one file), OBJ and STL. They are told apart by what is in them and
// the name.
#pragma once

#include <string>
#include <string_view>

#include "base/status.h"
#include "model/bundle.h"
#include "model/mesh.h"

namespace kortavo::model {

Status load(const std::string& path, Mesh& mesh);

// By its kind. `others` has the files it names. The files can be from anybody: nothing in them is taken for granted.
Status readGltf(std::string_view file, Mesh& mesh, const Bundle& others = {});
Status readObj(std::string_view file, Mesh& mesh, const Bundle& others = {});
Status readStl(std::string_view file, Mesh& mesh);

}  // namespace kortavo::model
