#pragma once

#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/status.h"
#include "timeline/project.h"

namespace kortavo::storage {

struct UserFont {
    std::string id, name;
};

// The fonts the user imported, for all projects: each a file in one folder, and a list of their names. The id comes from
// what is in the file, so a font is the same one on every phone. May be asked from any thread.
class UserFonts {
public:
    explicit UserFonts(std::string folder);

    std::vector<UserFont> all() const;  // the last one first
    // `fileName` is for a font that does not say what it is called. One that is there already stays as it is.
    Status add(std::string_view file, const std::string& fileName, std::string& id);
    Status remove(const std::string& id);

    // Where its file is; empty when it is not here.
    std::string pathOf(std::string_view id) const;

private:
    Status keep(std::vector<UserFont> next);
    std::string placeOf(std::string_view id) const;

    std::string folder_;
    mutable std::mutex mutex_;  // of what follows
    std::vector<UserFont> fonts_;
};

// Whether it is an id of such a font. A project may come from anybody, and the id becomes the name of a file.
bool isUserFont(std::string_view id);
// Those that texts of the project use.
std::set<std::string> userFontsOf(const timeline::Project& project);

constexpr size_t kLargestFont = 64 << 20;  // bytes

}  // namespace kortavo::storage
