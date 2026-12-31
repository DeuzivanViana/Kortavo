#pragma once

#include <string>
#include <vector>

#include "base/pixels.h"
#include "base/time.h"

namespace kortavo::studio {

// Which of its videos and photos the phone lets the program see.
enum class GalleryAccess { None, Some, All };

struct GalleryItem {
    std::string source;  // as in PickedFile
    std::string name, album;
    bool isVideo = false;
    Micros duration = 0;  // of a video

    bool operator==(const GalleryItem&) const = default;
};

// The videos and photos of the phone. platform/ implements it.
class Gallery {
public:
    virtual ~Gallery() = default;

    virtual GalleryAccess access() const = 0;
    // Asks the user for more. The answer is not told: access() changes.
    virtual void ask() = 0;
    // The newest first. From any thread.
    virtual std::vector<GalleryItem> list() = 0;
    // The middle of a small picture of one, `side` pixels wide and high; empty when it has none. From any thread.
    virtual Pixels picture(const GalleryItem& item, int side) = 0;
};

}  // namespace kortavo::studio
