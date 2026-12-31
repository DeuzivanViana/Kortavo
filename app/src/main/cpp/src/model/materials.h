// The materials of OBJ files, which are in MTL files.
#pragma once

#include <map>
#include <string>
#include <string_view>

#include "model/bundle.h"
#include "model/mesh.h"

namespace kortavo::model {

using Materials = std::map<std::string, Part, std::less<>>;  // by name; `first` and `count` say nothing

// Adds those of one file. Their pictures go into the mesh.
void readMaterials(std::string_view file, const Bundle& others, Mesh& mesh, Materials& materials);
// When no material names a picture: finds those of one material by their names, such as "car_BaseColor.png" and
// "car_Normal.png". False when there is no picture of a color.
bool guessMaps(const Bundle& others, Mesh& mesh, Part& look);

}  // namespace kortavo::model
