#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace kortavo::storage {

// What the user likes and what was used last, of each kind of thing there is to choose from: filters, fonts, transitions.
// Kinds and entries are ids; one that is unknown to this version is kept for another. Lives in a file of its own.
class Shelf {
public:
    static constexpr size_t kMostRecent = 8;

    explicit Shelf(std::string path);

    bool isFavorite(std::string_view kind, std::string_view id) const;
    // Puts it with the favorites, as the last, or takes it away. Returns whether it is one now.
    bool toggleFavorite(std::string_view kind, std::string_view id);
    void use(std::string_view kind, std::string_view id);

    std::vector<std::string> favorites(std::string_view kind) const;
    std::vector<std::string> recent(std::string_view kind) const;  // the last used first

private:
    struct Kept {
        std::vector<std::string> favorites, recent;
    };

    const Kept* find(std::string_view kind) const;
    void save() const;

    std::string path_;
    std::map<std::string, Kept, std::less<>> kinds_;
};

}  // namespace kortavo::storage
