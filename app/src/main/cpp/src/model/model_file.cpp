#include "model/model_file.h"

#include <algorithm>
#include <cctype>
#include <optional>

#include "base/files.h"

namespace kortavo::model {
namespace {

std::string extensionOf(std::string_view name) {
    const size_t point = name.rfind('.');
    std::string extension(point == std::string_view::npos ? std::string_view() : name.substr(point + 1));
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

}  // namespace

bool isModelName(std::string_view name) {
    const std::string extension = extensionOf(name);
    return extension == "glb" || extension == "obj" || extension == "stl";
}

Status load(const std::string& path, Mesh& mesh) {
    if (files::sizeOf(path) > kLargestFile) return Status::failure("This 3D file is too large");
    const std::optional<std::string> file = files::read(path);
    if (!file) return Status::failure("The file cannot be read");
    const std::string extension = extensionOf(path);
    Mesh read;
    Status status = file->starts_with("glTF") ? readGlb(*file, read)
                    : extension == "stl"      ? readStl(*file, read)
                    : extension == "obj"      ? readObj(*file, read)
                                              : Status::failure("Only GLB, OBJ and STL files can be opened as 3D");
    if (!status.ok()) return status;
    if (!fit(read)) return Status::failure("There is nothing to see in this 3D file");
    mesh = std::move(read);
    return Status::success();
}

}  // namespace kortavo::model
