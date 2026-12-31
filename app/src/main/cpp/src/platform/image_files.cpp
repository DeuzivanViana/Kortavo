#include "platform/image_files.h"

#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cstring>
#include <utility>

#include "base/files.h"
#include "media/exif.h"
#include "media/picture_size.h"
#include "platform/sdl_handles.h"

namespace kortavo::platform {
namespace {

constexpr int kLargestSide = 3072;
constexpr size_t kBeginning = 1 << 20;  // bytes; a photo says there which way is up

// What has been read, no larger than asked for. The beginning is that of its file.
media::FramePtr frameOf(SurfaceHandle surface, std::string_view beginning, int longest) {
    if (!surface) return nullptr;
    const float scale = static_cast<float>(longest) / static_cast<float>(std::max(surface->w, surface->h));
    if (scale < 1) {
        const auto side = [scale](int length) { return std::max(1, static_cast<int>(static_cast<float>(length) * scale)); };
        SurfaceHandle smaller(SDL_ScaleSurface(surface.get(), side(surface->w), side(surface->h), SDL_SCALEMODE_LINEAR));
        if (smaller) surface = std::move(smaller);
    }
    surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
    if (!surface) return nullptr;
    Pixels pixels = Pixels::blank(surface->w, surface->h);
    for (int y = 0; y < surface->h; y++) {
        std::memcpy(pixels.at(0, y), static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch, static_cast<size_t>(surface->w) * 4);
    }
    auto frame = std::make_shared<media::PixelFrame>(std::move(pixels));
    frame->rotation = media::exifRotation(reinterpret_cast<const uint8_t*>(beginning.data()), beginning.size());
    return frame;
}

}  // namespace

// Read piece by piece: it may as well be a movie of many gigabytes that the phone does not know.
media::FramePtr loadImage(const std::string& path) {
    const std::string beginning = files::readBeginning(path, kBeginning).value_or("");
    if (!media::fitsInMemory(beginning)) return nullptr;
    SDL_IOStream* const file = SDL_IOFromFile(path.c_str(), "rb");
    if (file == nullptr) return nullptr;
    return frameOf(SurfaceHandle(IMG_Load_IO(file, true)), beginning, kLargestSide);
}

media::FramePtr decodeImage(std::string_view file, int longest) {
    if (!media::fitsInMemory(file)) return nullptr;
    const auto stream = [file] { return SDL_IOFromConstMem(file.data(), file.size()); };
    SurfaceHandle surface(IMG_Load_IO(stream(), true));
    // Nothing in a TGA file, which many 3D models use, says that it is one.
    if (!surface) surface.reset(IMG_LoadTyped_IO(stream(), true, "TGA"));
    return frameOf(std::move(surface), file, longest);
}

Status savePng(const Pixels& pixels, const std::string& path) {
    if (pixels.empty()) return Status::failure("There is no picture to save");
    const SurfaceHandle surface(SDL_CreateSurfaceFrom(pixels.width, pixels.height, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(pixels.rgba.data()), pixels.width * 4));
    if (!surface || !IMG_SavePNG(surface.get(), path.c_str())) return Status::failure("The picture could not be saved");
    return Status::success();
}

}  // namespace kortavo::platform
