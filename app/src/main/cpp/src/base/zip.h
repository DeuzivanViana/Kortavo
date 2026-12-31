// Looks into a ZIP file that is in memory. Trusts nothing in it, as TarReader does.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kortavo {

struct ZipEntry {
    std::string name;  // with its folders
    size_t size = 0;   // opened
    size_t at = 0, packed = 0;
    int method = 0;
};

bool isZip(std::string_view file);
// The files in it, and no folders. Empty when it is damaged.
std::vector<ZipEntry> zipEntries(std::string_view file);
// What is in one of them. Nothing when it is damaged, encrypted, or packed in a way hardly anybody uses.
std::optional<std::string> unzipped(std::string_view file, const ZipEntry& entry);

}  // namespace kortavo
