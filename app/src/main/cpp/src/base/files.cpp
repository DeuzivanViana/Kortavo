#include "base/files.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "base/text.h"

namespace kortavo::files {

namespace fs = std::filesystem;

bool exists(const std::string& path) {
    std::error_code error;
    return !path.empty() && std::filesystem::is_regular_file(path, error);
}

int64_t sizeOf(const std::string& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    return error ? 0 : static_cast<int64_t>(size);
}

std::optional<std::string> read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(file), {});
}

std::optional<std::string> readBeginning(const std::string& path, size_t most) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::string bytes(most, '\0');
    file.read(bytes.data(), static_cast<std::streamsize>(most));
    bytes.resize(static_cast<size_t>(file.gcount()));
    return bytes;
}

std::vector<std::string> entriesOf(const std::string& folder) {
    std::vector<std::string> paths;
    std::error_code error;
    // A range-based loop would throw when the storage fails on the way.
    for (fs::directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error)) paths.push_back(entry->path().string());
    return paths;
}

Status write(const std::string& path, std::string_view contents) {
    const std::string partial = path + ".part";
    {
        std::ofstream file(partial, std::ios::binary | std::ios::trunc);
        file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        file.close();
        if (!file) return Status::failure("Could not write " + nameOf(path) + ": the storage may be full");
    }
    std::error_code error;
    fs::rename(partial, path, error);
    if (error) return Status::failure("Could not write " + nameOf(path) + ": " + error.message());
    return Status::success();
}

std::string join(const std::string& folder, std::string_view name) { return (fs::path(folder) / name).string(); }

std::string nameOf(const std::string& path) { return fs::path(path).filename().string(); }

std::string stemOf(const std::string& path) { return fs::path(path).stem().string(); }

std::string freePath(const std::string& folder, const std::string& name) {
    const fs::path wanted(name);
    std::string path = join(folder, name);
    std::error_code error;
    for (int n = 2; fs::exists(path, error); n++) {
        path = join(folder, wanted.stem().string() + ' ' + std::to_string(n) + wanted.extension().string());
    }
    return path;
}

std::string safeName(std::string_view name) {
    constexpr size_t kMostBytes = 120, kLongestExtension = 12;  // file systems take 255, and copies get a longer name
    std::string safe = validUtf8(name);
    for (char& c : safe) {
        if (static_cast<unsigned char>(c) < 32 || c == 127 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos) c = '-';
    }
    safe.erase(0, std::min(safe.find_first_not_of(". "), safe.size()));  // hidden, or a way to the folder above
    if (safe.empty()) return "File";
    if (safe.size() <= kMostBytes) return safe;
    const size_t point = safe.rfind('.');
    const std::string extension = point != std::string::npos && safe.size() - point <= kLongestExtension ? safe.substr(point) : "";
    return safe.substr(0, characterStart(safe, kMostBytes - extension.size())) + extension;
}

}  // namespace kortavo::files
