#include "storage/project_package.h"

#include <cstdio>
#include <filesystem>
#include <set>

#include "base/files.h"
#include "base/tar.h"
#include "storage/project_json.h"

namespace kortavo::storage {
namespace {

constexpr char kProject[] = "project.json", kMedia[] = "media/", kCover[] = "cover.png", kFonts[] = "fonts/";
constexpr int64_t kLargestProject = 64 << 20, kLargestCover = 16 << 20;  // bytes
constexpr size_t kLongestExtension = 8;

std::string numbered(size_t number, const std::string& path) {
    const std::string extension = std::filesystem::path(files::safeName(files::nameOf(path))).extension().string();
    return kMedia + std::to_string(number) + (extension.size() <= kLongestExtension ? extension : "");
}

Status write(const ProjectStore& store, const UserFonts& fonts, const std::string& id, const std::string& path, Progress& progress) {
    timeline::Project project;
    if (Status status = store.load(id, project); !status.ok()) return status;
    const std::set<timeline::AssetId> used = timeline::usedAssets(project);
    std::erase_if(project.assets, [&used](const timeline::Asset& asset) { return !used.contains(asset.id); });
    std::vector<std::pair<std::string, std::string>> media;  // name and path
    int64_t all = 1, done = 0;
    size_t number = 0;
    const auto pack = [&](std::string& path) {
        const std::string name = numbered(++number, path);
        // One that is missing here stays missing there, and the rest goes on.
        if (files::exists(path)) {
            all += files::sizeOf(path);
            media.emplace_back(name, path);
        }
        path = name;
    };
    for (timeline::Asset& asset : project.assets) {
        pack(asset.path);
        for (timeline::Cutout& cutout : asset.cutouts) pack(cutout.path);
    }
    std::vector<std::pair<std::string, std::string>> letters;
    for (const std::string& font : userFontsOf(project)) {
        const std::string file = fonts.pathOf(font);
        if (file.empty()) continue;
        all += files::sizeOf(file);
        letters.emplace_back(kFonts + font, file);
    }
    std::error_code error;
    const auto room = std::filesystem::space(std::filesystem::path(path).parent_path(), error);
    if (!error && room.available < static_cast<std::uintmax_t>(all)) return Status::failure("There is not enough room for a copy of the files: " + std::to_string(all / 1'000'000) + " MB");

    TarWriter tar(path);
    if (Status status = tar.add(kProject, toJson(project)); !status.ok()) return status;
    if (const std::string cover = store.coverPath(id); files::exists(cover) && files::sizeOf(cover) <= kLargestCover) {
        if (Status status = tar.addFile(kCover, cover, [](int64_t) { return true; }); !status.ok()) return status;
    }
    for (const auto& [name, from] : letters) {
        if (Status status = tar.addFile(name, from, [&progress](int64_t) { return !progress.cancelled(); }); !status.ok()) return status;
    }
    for (const auto& [name, from] : media) {
        progress.enter("Packing " + files::nameOf(from));
        const Status status = tar.addFile(name, from, [&](int64_t bytes) {
            done += bytes;
            progress.count(done, all, Progress::Unit::Bytes);
            return !progress.cancelled();
        });
        if (!status.ok()) return status;
    }
    return tar.finish();
}

Status readInto(ProjectStore& store, UserFonts& fonts, const std::string& id, TarReader& tar, const timeline::Project& project, int64_t all, Progress& progress) {
    std::set<std::string> wanted;
    for (const timeline::Asset& asset : project.assets) {
        wanted.insert(asset.path);
        for (const timeline::Cutout& cutout : asset.cutouts) wanted.insert(cutout.path);
    }
    std::set<std::string> wantedFonts;
    for (const std::string& font : userFontsOf(project)) wantedFonts.insert(kFonts + font);
    int64_t done = 0;
    while (const auto entry = tar.next()) {
        done += entry->size;
        if (entry->isFile && wantedFonts.erase(entry->name) == 1) {
            // One that cannot be used is no reason to lose the project.
            std::string font;
            if (const auto letters = tar.read(static_cast<int64_t>(kLargestFont))) (void)fonts.add(*letters, "Font", font);
            continue;
        }
        const std::string file = files::nameOf(entry->name);
        const bool isCover = entry->name == kCover && entry->size <= kLargestCover;
        // Exactly as this program names them. Each is taken once.
        const bool isMedia = entry->name == kMedia + file && file == files::safeName(file) && wanted.erase(entry->name) == 1;
        if (!entry->isFile || !(isCover || isMedia)) continue;
        int64_t here = done - entry->size;
        const Status status = tar.extract(isCover ? store.coverPath(id) : files::join(store.mediaFolder(id), file), [&](int64_t bytes) {
            here += bytes;
            progress.count(here, all, Progress::Unit::Bytes);
            return !progress.cancelled();
        });
        if (!status.ok()) return status;
    }
    return tar.failed() ? Status::failure("This project file is damaged or was not copied to its end") : Status::success();
}

}  // namespace

Status packProject(const ProjectStore& store, const UserFonts& fonts, const std::string& id, const std::string& path, Progress& progress) {
    Status status = write(store, fonts, id, path, progress);
    if (!status.ok()) std::remove(path.c_str());
    return status;
}

Status unpackProject(ProjectStore& store, UserFonts& fonts, const std::string& path, Progress& progress, std::string& id) {
    TarReader tar(path);
    const auto first = tar.next();
    const std::optional<std::string> json = first && first->isFile && first->name == kProject ? tar.read(kLargestProject) : std::nullopt;
    if (!json) return Status::failure("This is not a Kortavo project");
    timeline::Project project;
    if (Status status = fromJson(*json, project); !status.ok()) return status;
    if (Status status = store.create(project, id); !status.ok()) return status;
    Status status = readInto(store, fonts, id, tar, project, std::max<int64_t>(files::sizeOf(path), 1), progress);
    if (!status.ok()) (void)store.remove(id);
    return status;
}

}  // namespace kortavo::storage
