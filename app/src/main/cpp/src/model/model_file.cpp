#include "model/model_file.h"

#include <algorithm>
#include <cctype>

namespace kortavo::model {
namespace {

bool endsWith(std::string_view name, std::string_view ending) {
    return name.size() >= ending.size() && std::equal(ending.begin(), ending.end(), name.end() - static_cast<std::ptrdiff_t>(ending.size()), [](char a, char b) { return a == std::tolower(static_cast<unsigned char>(b)); });
}

}  // namespace

Status load(const std::string& path, Mesh& mesh) {
    Bundle bundle;
    if (Status status = Bundle::open(path, bundle); !status.ok()) return status;
    const std::string_view file = bundle.model();
    Mesh read;
    Status status = file.starts_with("glTF") || endsWith(bundle.name(), ".gltf") ? readGltf(file, read, bundle)
                    : endsWith(bundle.name(), ".stl")                            ? readStl(file, read)
                    : endsWith(bundle.name(), ".obj")                            ? readObj(file, read, bundle)
                                                      : Status::failure("Only GLB, glTF, OBJ and STL files, or a ZIP with one, can be opened as 3D");
    if (!status.ok()) return status;
    if (!fit(read)) return Status::failure("There is nothing to see in this 3D file");
    mesh = std::move(read);
    return Status::success();
}

}  // namespace kortavo::model
