#include "base/zip.h"

#include <cstdint>

#include "base/inflate.h"

namespace kortavo {
namespace {

constexpr std::string_view kLocalHead("PK\3\4", 4), kListHead("PK\1\2", 4), kEndHead("PK\5\6", 4);
constexpr size_t kLocalLength = 30, kListLength = 46, kEndLength = 22, kLongestNote = 0xFFFF;
constexpr int kStored = 0, kDeflated = 8, kUnreadable = -1;

// The caller has looked that there is so much.
size_t numberAt(std::string_view file, size_t at, size_t bytes) {
    size_t number = 0;
    for (size_t i = bytes; i-- > 0;) number = number << 8 | static_cast<uint8_t>(file[at + i]);
    return number;
}

}  // namespace

bool isZip(std::string_view file) { return file.starts_with(kLocalHead); }

std::vector<ZipEntry> zipEntries(std::string_view file) {
    std::vector<ZipEntry> entries;
    if (file.size() < kEndLength) return entries;
    // The list of all files is at the end, before a note of any length.
    const size_t end = file.rfind(kEndHead, file.size() - kEndLength);
    if (end == std::string_view::npos || file.size() - end > kEndLength + kLongestNote) return entries;
    size_t at = numberAt(file, end + 16, 4);
    for (size_t left = numberAt(file, end + 10, 2); left > 0; left--) {
        if (at > file.size() || file.size() - at < kListLength || file.substr(at, 4) != kListHead) return {};
        const size_t name = numberAt(file, at + 28, 2), rest = numberAt(file, at + 30, 2) + numberAt(file, at + 32, 2);
        if (name > file.size() - at - kListLength) return {};
        const bool isEncrypted = (numberAt(file, at + 8, 2) & 1) != 0;
        ZipEntry entry{std::string(file.substr(at + kListLength, name)), numberAt(file, at + 24, 4), numberAt(file, at + 42, 4), numberAt(file, at + 20, 4),
                       isEncrypted ? kUnreadable : static_cast<int>(numberAt(file, at + 10, 2))};
        at += kListLength + name + rest;
        if (!entry.name.empty() && entry.name.back() != '/') entries.push_back(std::move(entry));
    }
    return entries;
}

std::optional<std::string> unzipped(std::string_view file, const ZipEntry& entry) {
    if (entry.at > file.size() || file.size() - entry.at < kLocalLength || file.substr(entry.at, 4) != kLocalHead) return std::nullopt;
    const size_t begin = entry.at + kLocalLength + numberAt(file, entry.at + 26, 2) + numberAt(file, entry.at + 28, 2);
    if (begin > file.size() || entry.packed > file.size() - begin) return std::nullopt;
    const std::string_view packed = file.substr(begin, entry.packed);
    if (entry.method == kStored && entry.packed == entry.size) return std::string(packed);
    return entry.method == kDeflated ? inflated(packed, entry.size) : std::nullopt;
}

}  // namespace kortavo
