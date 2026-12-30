#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace kortavo::media {

struct PictureSize {
    int64_t width = 0, height = 0;
};

// What the beginning of a PNG, JPEG or WebP file says of its size: known before all of it is unpacked, which takes four
// bytes for each pixel however small the file is.
std::optional<PictureSize> pictureSize(std::string_view beginning);

// True when it can be unpacked in the memory of a phone, or when it does not say how large it is.
bool fitsInMemory(std::string_view beginning);

}  // namespace kortavo::media
