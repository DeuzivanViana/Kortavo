#include "platform/desktop_gallery.h"

#ifndef __ANDROID__

#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <utility>

#include "base/files.h"
#include "platform/platform_media.h"

namespace kortavo::platform {
namespace {

namespace fs = std::filesystem;

// The middle of `frame`, upright.
Pixels squareOf(const media::Frame& frame, int side) {
    const Pixels* const from = frame.pixels();
    if (from == nullptr || from->empty()) return {};
    Pixels square = Pixels::blank(side, side);
    const int length = std::min(from->width, from->height), left = (from->width - length) / 2, top = (from->height - length) / 2;
    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            int u = x, v = y;
            for (int turned = 0; turned < frame.rotation; turned += 90) u = std::exchange(v, side - 1 - u);
            std::copy_n(from->at(left + u * length / side, top + v * length / side), 4, square.at(x, y));
        }
    }
    return square;
}

}  // namespace

DesktopGallery::DesktopGallery() : library_(makeMediaLibrary()) {}

std::vector<studio::GalleryItem> DesktopGallery::list() {
    std::vector<std::pair<fs::file_time_type, studio::GalleryItem>> found;
    for (const SDL_Folder which : {SDL_FOLDER_PICTURES, SDL_FOLDER_VIDEOS}) {
        const char* const folder = SDL_GetUserFolder(which);
        if (folder == nullptr) continue;
        std::error_code error;
        for (fs::recursive_directory_iterator at(folder, fs::directory_options::skip_permission_denied, error), end; !error && at != end; at.increment(error)) {
            std::error_code ignored;
            timeline::Asset asset;
            if (!at->is_regular_file(ignored) || !library_->probe(at->path().string(), asset).ok() || asset.kind == timeline::AssetKind::Audio) continue;
            const bool isVideo = asset.kind == timeline::AssetKind::Video;
            found.push_back({at->last_write_time(ignored),
                             {.source = at->path().string(), .name = at->path().filename().string(), .album = at->path().parent_path().filename().string(), .isVideo = isVideo, .duration = asset.duration}});
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<studio::GalleryItem> items;
    for (auto& [time, item] : found) items.push_back(std::move(item));
    return items;
}

Pixels DesktopGallery::picture(const studio::GalleryItem& item, int side) {
    media::FramePtr frame;
    if (!item.isVideo) frame = library_->loadImage(item.source);
    else if (const auto video = library_->openVideo(item.source)) frame = video->frameAt(0);
    return frame ? squareOf(*frame, side) : Pixels{};
}

}  // namespace kortavo::platform

#endif
