#pragma once

#include <string>
#include <vector>

#include "base/status.h"
#include "timeline/clip.h"

namespace kortavo::storage {

// A moving background the user made, kept with a name for every project.
struct BackdropStyle {
    int id = 0;  // never used again, and what it stands for never changes
    std::string name;
    timeline::BackdropContent content;
};

// All of them, the latest first.
struct BackdropShelf {
    int lastId = 0;
    std::vector<BackdropStyle> styles;
};

// Keeps them in a file. One that is damaged or missing gives an empty shelf; what cannot be written does not change it.
class BackdropStyles {
public:
    explicit BackdropStyles(std::string path);

    const std::vector<BackdropStyle>& all() const { return now_.styles; }
    const BackdropStyle* find(int id) const;
    // `base`, or "`base` 2" when there is one already.
    std::string freeName(const std::string& base) const;

    Status add(const std::string& name, timeline::BackdropContent content);
    Status rename(int id, const std::string& name);
    // Another look under the same name, in the same place.
    Status replace(int id, timeline::BackdropContent content);
    Status remove(int id);

private:
    Status keep(BackdropShelf next);

    std::string path_;
    BackdropShelf now_;
};

}  // namespace kortavo::storage
