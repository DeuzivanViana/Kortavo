#include "studio/font_import.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>

#include "base/files.h"
#include "base/zip.h"

namespace kortavo::studio {
namespace {

constexpr int64_t kLargestFile = 256 << 20;  // bytes; a ZIP is read whole
constexpr size_t kMostFonts = 100;           // of one ZIP

bool isFontName(const std::string& name) {
    std::string extension = std::filesystem::path(name).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // Computers by Apple put notes with the same names beside the files.
    return (extension == ".ttf" || extension == ".otf" || extension == ".ttc") && !files::nameOf(name).starts_with(".");
}

Status addOne(storage::UserFonts& fonts, std::string_view file, const std::string& name, ImportedFonts& imported) {
    std::string id;
    Status status = fonts.add(file, name, id);
    if (status.ok() && std::find(imported.ids.begin(), imported.ids.end(), id) == imported.ids.end()) imported.ids.push_back(id);
    return status;
}

Status addZip(storage::UserFonts& fonts, std::string_view zip, ImportedFonts& imported, const Progress& progress) {
    Status problem = Status::success();
    size_t found = 0;
    for (const ZipEntry& entry : zipEntries(zip)) {
        if (progress.cancelled()) return Status::cancelled();
        if (!isFontName(entry.name) || entry.size > storage::kLargestFont) continue;
        if (++found > kMostFonts) return Status::failure("only the first " + std::to_string(kMostFonts) + " fonts were taken");
        const std::optional<std::string> file = unzipped(zip, entry);
        if (Status status = file ? addOne(fonts, *file, entry.name, imported) : Status::failure("This ZIP is damaged"); !status.ok()) problem = status;
    }
    return found == 0 ? Status::failure("There is no TTF or OTF font in this ZIP") : problem;
}

}  // namespace

void importFonts(Tools& tools, Worker& worker, std::vector<PickedFile> files, std::function<void(const ImportedFonts&)> done) {
    if (files.empty()) return;
    auto imported = std::make_shared<ImportedFonts>();
    worker.run(
        "Importing fonts",
        [&tools, files = std::move(files), imported](Progress& progress) {
            for (size_t i = 0; i < files.size() && !progress.cancelled(); i++) {
                const auto count = static_cast<double>(files.size());
                progress.beginPart(static_cast<double>(i) / count, static_cast<double>(i + 1) / count, files[i].name);
                const std::string path = files::freePath(tools.store.exportFolder(), "incoming.font");
                Status status = tools.phone.copy(files[i].source, path, progress);
                if (status.ok() && files::sizeOf(path) > kLargestFile) status = Status::failure("This file is too large for a font");
                if (status.ok()) {
                    const std::string file = files::read(path).value_or("");
                    status = isZip(file) ? addZip(tools.fonts, file, *imported, progress) : addOne(tools.fonts, file, files[i].name, *imported);
                }
                std::remove(path.c_str());
                if (!status.ok() && !status.wasCancelled()) imported->problem = files[i].name + ": " + status.message();
            }
            return Status::success();
        },
        [imported, done = std::move(done)](const Status&) { done(*imported); });
}

}  // namespace kortavo::studio
