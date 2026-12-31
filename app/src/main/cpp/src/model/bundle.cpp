#include "model/bundle.h"

#include <algorithm>
#include <array>
#include <cctype>

#include "base/files.h"
#include "base/tar.h"

namespace kortavo::model {
namespace {

constexpr size_t kMostFiles = 2000;
constexpr std::string_view kPackEnding = ".tar";
// The best comes first: what tells the most about how the model looks.
constexpr std::array<std::string_view, 4> kModels{".glb", ".gltf", ".obj", ".stl"};

// In small letters, and with the slashes of everybody.
std::string plain(std::string_view name) {
    std::string low(name);
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return c == '\\' ? '/' : static_cast<char>(std::tolower(c)); });
    return low;
}

std::string_view lastOf(std::string_view path) { return path.substr(path.find_last_of('/') + 1); }

size_t rankOf(std::string_view name) {
    const std::string low = plain(name);
    // What a Mac adds to each file of a ZIP has its name, and is none.
    if (lastOf(low).starts_with("._")) return kModels.size();
    return static_cast<size_t>(std::find_if(kModels.begin(), kModels.end(), [&low](std::string_view ending) { return low.ends_with(ending); }) - kModels.begin());
}

}  // namespace

Role roleOf(std::string_view name) {
    const std::string low = plain(name);
    if (low.ends_with(".obj") || low.ends_with(".gltf")) return Role::Open;
    // Some apps tell no ending; what is in it will say.
    const bool isWhole = low.ends_with(".glb") || low.ends_with(".stl") || low.ends_with(".zip") || lastOf(low).find('.') == std::string_view::npos;
    return isWhole ? Role::Whole : Role::Part;
}

Status pack(const std::vector<Member>& members, const std::string& path) {
    int64_t size = 0;
    for (const Member& member : members) size += files::sizeOf(member.path);
    if (size > kLargestFile) return Status::failure("These files are too large together");
    TarWriter writer(path);
    for (const Member& member : members) {
        if (Status status = writer.addFile(member.name, member.path, [](int64_t) { return true; }); !status.ok()) return status;
    }
    return writer.finish();
}

Bundle::Bundle(std::vector<std::pair<std::string, std::string>> files) {
    for (auto& [name, contents] : files) pieces_.push_back({std::move(name), std::move(contents), std::nullopt});
    (void)choose();
}

Status Bundle::open(const std::string& path, Bundle& bundle) {
    if (files::sizeOf(path) > kLargestFile) return Status::failure("This 3D file is too large");
    Bundle read;
    if (path.ends_with(kPackEnding)) {
        TarReader reader(path);
        while (const auto entry = reader.next()) {
            if (!entry->isFile || read.pieces_.size() >= kMostFiles) continue;
            std::optional<std::string> contents = reader.read(kLargestFile);
            if (!contents) return Status::failure("The file cannot be read");
            read.pieces_.push_back({entry->name, std::move(*contents), std::nullopt});
        }
        if (reader.failed()) return Status::failure("This 3D file is damaged");
    } else {
        std::optional<std::string> file = files::read(path);
        if (!file) return Status::failure("The file cannot be read");
        if (!isZip(*file)) {
            bundle.pieces_.clear();
            bundle.name_ = files::nameOf(path);
            bundle.model_ = std::move(*file);
            return Status::success();
        }
        read.zip_ = std::move(*file);
        for (ZipEntry& entry : zipEntries(read.zip_)) {
            if (read.pieces_.size() >= kMostFiles) break;
            read.pieces_.push_back({entry.name, "", std::move(entry)});
        }
        if (read.pieces_.empty()) return Status::failure("This ZIP file is damaged or empty");
    }
    if (Status status = read.choose(); !status.ok()) return status;
    bundle = std::move(read);
    return Status::success();
}

Status Bundle::choose() {
    const auto sizeOf = [](const Piece& piece) { return piece.packed ? piece.packed->size : piece.contents.size(); };
    const auto best = std::min_element(pieces_.begin(), pieces_.end(), [&](const Piece& a, const Piece& b) {
        const size_t first = rankOf(a.name), second = rankOf(b.name);
        return first != second ? first < second : sizeOf(a) > sizeOf(b);
    });
    if (best == pieces_.end() || rankOf(best->name) == kModels.size()) return Status::failure("There is no GLB, glTF, OBJ or STL model in it");
    std::optional<std::string> contents = contentsOf(*best);
    if (!contents) return Status::failure("\"" + best->name + "\" in the ZIP file cannot be opened");
    name_ = best->name;
    model_ = std::move(*contents);
    return Status::success();
}

std::optional<std::string> Bundle::contentsOf(const Piece& piece) const {
    if (!piece.packed) return piece.contents;
    return piece.packed->size > static_cast<size_t>(kLargestFile) ? std::nullopt : unzipped(zip_, *piece.packed);
}

std::optional<std::string> Bundle::find(std::string_view reference) const {
    std::string wanted = plain(reference);
    while (wanted.starts_with("./")) wanted.erase(0, 2);
    if (wanted.empty()) return std::nullopt;
    const std::string model = plain(name_), beside = model.substr(0, model.size() - lastOf(model).size()) + wanted;
    const Piece* found = nullptr;
    for (const Piece& piece : pieces_) {
        const std::string name = plain(piece.name);
        if (name == beside) return contentsOf(piece);
        if (found == nullptr && lastOf(name) == lastOf(wanted)) found = &piece;
    }
    return found == nullptr ? std::nullopt : contentsOf(*found);
}

std::vector<std::string> Bundle::namesWith(std::string_view ending) const {
    std::vector<std::string> names;
    for (const Piece& piece : pieces_) {
        const std::string name = plain(piece.name);
        if (name.ends_with(ending) && !lastOf(name).starts_with("._")) names.push_back(piece.name);
    }
    return names;
}

}  // namespace kortavo::model
