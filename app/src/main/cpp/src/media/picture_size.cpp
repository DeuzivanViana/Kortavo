#include "media/picture_size.h"

namespace kortavo::media {
namespace {

constexpr int64_t kMostPixels = 128'000'000;  // the cameras of phones go up to 108 million

using Bytes = std::string_view;

int64_t bigEndian(Bytes file, size_t at, size_t bytes) {
    int64_t value = 0;
    for (size_t i = 0; i < bytes; i++) value = value << 8 | static_cast<uint8_t>(file[at + i]);
    return value;
}

int64_t littleEndian(Bytes file, size_t at, size_t bytes) {
    int64_t value = 0;
    for (size_t i = bytes; i-- > 0;) value = value << 8 | static_cast<uint8_t>(file[at + i]);
    return value;
}

std::optional<PictureSize> sizeOfPng(Bytes file) {
    if (file.size() < 24) return std::nullopt;
    return PictureSize{bigEndian(file, 16, 4), bigEndian(file, 20, 4)};
}

std::optional<PictureSize> sizeOfJpeg(Bytes file) {
    for (size_t at = 2; at + 9 <= file.size();) {
        if (static_cast<uint8_t>(file[at]) != 0xFF) return std::nullopt;
        const auto marker = static_cast<uint8_t>(file[at + 1]);
        if (marker == 0xFF) {  // may stand before a marker any number of times
            at++;
            continue;
        }
        const bool isFrame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
        if (isFrame) return PictureSize{bigEndian(file, at + 7, 2), bigEndian(file, at + 5, 2)};
        at += 2 + static_cast<size_t>(bigEndian(file, at + 2, 2));
    }
    return std::nullopt;
}

std::optional<PictureSize> sizeOfWebp(Bytes file) {
    if (file.size() < 30) return std::nullopt;
    const Bytes kind = file.substr(12, 4);
    if (kind == "VP8X") return PictureSize{littleEndian(file, 24, 3) + 1, littleEndian(file, 27, 3) + 1};
    if (kind == "VP8L") {
        const int64_t both = littleEndian(file, 21, 4);
        return PictureSize{(both & 0x3FFF) + 1, (both >> 14 & 0x3FFF) + 1};
    }
    if (kind == "VP8 ") return PictureSize{littleEndian(file, 26, 2) & 0x3FFF, littleEndian(file, 28, 2) & 0x3FFF};
    return std::nullopt;
}

}  // namespace

std::optional<PictureSize> pictureSize(std::string_view beginning) {
    if (beginning.starts_with("\x89PNG")) return sizeOfPng(beginning);
    if (beginning.starts_with("\xFF\xD8")) return sizeOfJpeg(beginning);
    if (beginning.starts_with("RIFF") && beginning.substr(0, 12).ends_with("WEBP")) return sizeOfWebp(beginning);
    return std::nullopt;
}

bool fitsInMemory(std::string_view beginning) {
    const std::optional<PictureSize> size = pictureSize(beginning);
    return !size || size->height == 0 || size->width <= kMostPixels / size->height;
}

}  // namespace kortavo::media
