#pragma once

#ifndef __ANDROID__

#include <memory>
#include <string>

#include "media/media_library.h"
#include "studio/gallery.h"

namespace kortavo::platform {

// The folders for pictures and videos of a computer, standing in for the gallery of a phone.
class DesktopGallery final : public studio::Gallery {
public:
    DesktopGallery();

    studio::GalleryAccess access() const override { return studio::GalleryAccess::All; }
    void ask() override {}
    std::vector<studio::GalleryItem> list() override;
    Pixels picture(const studio::GalleryItem& item, int side) override;

private:
    std::unique_ptr<media::MediaLibrary> library_;
};

}  // namespace kortavo::platform

#endif
