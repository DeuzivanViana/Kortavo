#pragma once

#include <memory>
#include <string>
#include <vector>

#include "base/pixels.h"
#include "base/status.h"
#include "model/mesh.h"

namespace kortavo::media {

class MediaLibrary;

// A 3D file, ready to draw.
struct Model {
    model::Mesh mesh;                                     // without the files of its pictures
    std::vector<std::shared_ptr<const Pixels>> pictures;  // in the same order; null when one cannot be read
    std::vector<std::string> missing;                     // names of files it should have, and of pictures that cannot be read
};
using ModelPtr = std::shared_ptr<const Model>;

// Takes a moment.
Status loadModel(MediaLibrary& library, const std::string& path, ModelPtr& model);

}  // namespace kortavo::media
