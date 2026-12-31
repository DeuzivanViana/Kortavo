// A model and the files it names, such as its materials and pictures. In the project they are one file: the model alone, a ZIP
// as it was found, or a tar of what was chosen together.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/status.h"
#include "base/zip.h"

namespace kortavo::model {

constexpr int64_t kLargestFile = 200 << 20;  // bytes

class Bundle {
public:
    Bundle() = default;
    // Files that are in memory already; the first model among them is the one.
    explicit Bundle(std::vector<std::pair<std::string, std::string>> files);

    static Status open(const std::string& path, Bundle& bundle);

    // The model itself.
    const std::string& name() const { return name_; }
    std::string_view model() const { return model_; }
    // Another file by what the model calls it. A folder that is not there, or other capitals, do no harm: many models were
    // moved since they were made. Nothing when it is not there.
    std::optional<std::string> find(std::string_view reference) const;
    // All that end so, such as ".mtl"; in small letters.
    std::vector<std::string> namesWith(std::string_view ending) const;

private:
    struct Piece {
        std::string name, contents;
        std::optional<ZipEntry> packed;  // then the contents are still in the ZIP
    };

    Status choose();
    std::optional<std::string> contentsOf(const Piece& piece) const;

    std::string name_, model_, zip_;
    std::vector<Piece> pieces_;
};

// How a file that was chosen goes together with the others. By its name.
enum class Role {
    Whole,  // has everything in itself: GLB, STL, ZIP
    Open,   // names others: OBJ, glTF
    Part    // is named by others: materials, pictures, data
};
Role roleOf(std::string_view name);

struct Member {
    std::string name, path;
};
// Puts files into one that Bundle::open() takes.
Status pack(const std::vector<Member>& members, const std::string& path);

}  // namespace kortavo::model
