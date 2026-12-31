#include "engine/preview_cache.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <vector>

#include "base/files.h"

namespace kortavo::engine {
namespace {

using File = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

constexpr int kLargestSide = 1024;
constexpr size_t kMostPictures = 900;  // of one file: about 40 MB

// Before the pixels of each picture, which take two bytes each.
struct Head {
    int64_t time;
    int32_t width, height;
};

File open(const std::string& path, const char* mode) { return {std::fopen(path.c_str(), mode), std::fclose}; }

bool readHead(std::FILE* file, Head& head) {
    return std::fread(&head, sizeof head, 1, file) == 1 && head.width > 0 && head.height > 0 && head.width <= kLargestSide && head.height <= kLargestSide;
}

// One after the other in a file, in the order they were made.
struct KeptPiece {
    uint32_t index;
    audio::Waveform::Piece piece;
};

struct Bytes {
    const void* data;
    size_t size;
};

// Where in the file they begin, or -1 when the storage is full: half of them would hide those that come later.
long append(const std::string& path, std::initializer_list<Bytes> parts) {
    File file = open(path, "ab");
    if (!file || std::fseek(file.get(), 0, SEEK_END) != 0) return -1;
    const long at = std::ftell(file.get());
    bool isWritten = true;
    for (const Bytes& part : parts) isWritten = isWritten && std::fwrite(part.data, 1, part.size, file.get()) == part.size;
    if (std::fclose(file.release()) == 0 && isWritten) return at;
    std::error_code error;
    std::filesystem::resize_file(path, static_cast<uintmax_t>(at), error);
    return -1;
}

size_t countOf(const Head& head) { return static_cast<size_t>(head.width) * static_cast<size_t>(head.height); }

uint16_t packed(const uint8_t* p) { return static_cast<uint16_t>((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3); }

void unpack(uint16_t value, uint8_t* p) {
    const int r = value >> 11, g = value >> 5 & 63, b = value & 31;
    p[0] = static_cast<uint8_t>(r << 3 | r >> 2);
    p[1] = static_cast<uint8_t>(g << 2 | g >> 4);
    p[2] = static_cast<uint8_t>(b << 3 | b >> 2);
    p[3] = 255;
}

}  // namespace

PreviewCache::PreviewCache(std::string folder) : folder_(std::move(folder)) {
    std::error_code error;
    if (!folder_.empty()) std::filesystem::create_directories(folder_, error);
}

std::string PreviewCache::pathFor(const timeline::Asset& asset, const char* extension) const {
    if (folder_.empty()) return {};
    // With its size: another file may come under the name of one that was deleted.
    std::error_code error;
    const auto size = std::filesystem::file_size(asset.path, error);
    return files::join(folder_, files::nameOf(asset.path) + '.' + std::to_string(error ? 0 : size) + extension);
}

PreviewCache::Index& PreviewCache::indexOf(const timeline::Asset& asset) {
    const auto [index, isNew] = indexes_.try_emplace(asset.id);
    if (!isNew) return index->second;
    const std::string path = pathFor(asset, ".pictures");
    const File file = open(path, "rb");
    if (!file) return index->second;
    std::error_code error;
    const auto size = static_cast<long>(std::filesystem::file_size(path, error));
    if (error) return index->second;
    Head head{};
    long whole = 0;  // so much of the file can be read
    while (whole < size && readHead(file.get(), head)) {
        const long next = whole + static_cast<long>(sizeof head + countOf(head) * 2);
        if (next > size || std::fseek(file.get(), next, SEEK_SET) != 0) break;
        index->second[head.time] = whole;
        whole = next;
    }
    // The program ended while the last one was written. What came behind it would never be found.
    if (whole < size) std::filesystem::resize_file(path, static_cast<uintmax_t>(whole), error);
    return index->second;
}

std::shared_ptr<const Pixels> PreviewCache::picture(const timeline::Asset& asset, Micros time) {
    if (folder_.empty()) return nullptr;
    const std::lock_guard lock(mutex_);
    const Index& index = indexOf(asset);
    const auto place = index.find(time);
    if (place == index.end()) return nullptr;
    const File file = open(pathFor(asset, ".pictures"), "rb");
    Head head{};
    if (!file || std::fseek(file.get(), place->second, SEEK_SET) != 0 || !readHead(file.get(), head)) return nullptr;
    std::vector<uint16_t> values(countOf(head));
    if (std::fread(values.data(), 2, values.size(), file.get()) != values.size()) return nullptr;
    auto pixels = std::make_shared<Pixels>(Pixels::blank(head.width, head.height));
    for (size_t i = 0; i < values.size(); i++) unpack(values[i], pixels->rgba.data() + i * 4);
    return pixels;
}

void PreviewCache::add(const timeline::Asset& asset, Micros time, const Pixels& pixels) {
    if (folder_.empty() || pixels.empty()) return;
    const std::lock_guard lock(mutex_);
    Index& index = indexOf(asset);
    if (index.size() >= kMostPictures || index.count(time) != 0) return;
    const Head head{time, pixels.width, pixels.height};
    std::vector<uint16_t> values(countOf(head));
    for (size_t i = 0; i < values.size(); i++) values[i] = packed(pixels.rgba.data() + i * 4);
    const long at = append(pathFor(asset, ".pictures"), {{&head, sizeof head}, {values.data(), values.size() * sizeof values[0]}});
    if (at >= 0) index[time] = at;
}

void PreviewCache::restore(const timeline::Asset& asset, audio::Waveform& waveform) {
    if (folder_.empty()) return;
    const std::lock_guard lock(mutex_);
    std::error_code error;
    std::filesystem::remove(pathFor(asset, ".wave"), error);  // what older versions kept
    const std::string path = pathFor(asset, ".sound");
    const File file = open(path, "rb");
    if (!file) return;
    uintmax_t whole = 0;
    for (KeptPiece kept; std::fread(&kept, sizeof kept, 1, file.get()) == 1; whole += sizeof kept) {
        if (kept.index < waveform.pieces.size()) waveform.pieces[kept.index] = std::make_shared<const audio::Waveform::Piece>(kept.piece);
    }
    // The program ended while the last one was written: those that come behind it would be read wrong.
    if (const auto size = std::filesystem::file_size(path, error); !error && size > whole) std::filesystem::resize_file(path, whole, error);
}

void PreviewCache::add(const timeline::Asset& asset, size_t index, const audio::Waveform::Piece& piece) {
    if (folder_.empty()) return;
    const std::lock_guard lock(mutex_);
    const KeptPiece kept{static_cast<uint32_t>(index), piece};
    append(pathFor(asset, ".sound"), {{&kept, sizeof kept}});
}

}  // namespace kortavo::engine
