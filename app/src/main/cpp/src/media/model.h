#pragma once

#include <memory>
#include <string>
#include <vector>

#include "base/pixels.h"
#include "model/mesh.h"

namespace kortavo::media {

class MediaLibrary;

// A 3D file, ready to draw.
struct Model {
    model::Mesh mesh;                                     // without the files of its pictures
    std::vector<std::shared_ptr<const Pixels>> pictures;  // in the same order; null when one cannot be read
};
using ModelPtr = std::shared_ptr<const Model>;

// Null when it cannot be read. Takes a moment.
ModelPtr loadModel(MediaLibrary& library, const std::string& path);

}  // namespace kortavo::media
