#include "storage/project_package.h"

#include <cstdio>
#include <filesystem>
#include <set>

#include "base/files.h"
#include "base/tar.h"
#include "storage/project_json.h"

namespace kortavo::storage {
namespace {

constexpr char kProject[] = "project.json", kMedia[] = "media/", kCover[] = "cover.png";
constexpr int64_t kLargestProject = 64 << 20, kLargestCover = 16 << 20;  // bytes
constexpr size_t kLongestExtension = 8;

// The ones a clip shows, and those they were made of.
std::set<timeline::AssetId> usedBy(const timeline::Project& project) {
    std::set<timeline::AssetId> used;
    for (const timeline::Track& track : project.tracks) {
        for (const timeline::Clip& clip : track.clips) {
            const auto* media = clip.as<timeline::MediaContent>();
            const timeline::Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
            if (asset == nullptr) continue;
            used.insert(asset->id);
            if (project.asset(asset->reversedOf) != nullptr) used.insert(asset->reversedOf);
        }
    }
    return used;
}

std::string numbered(size_t number, const std::string& path) {
    const std::string extension = std::filesystem::path(files::safeName(files::nameOf(path))).extension().string();
    return kMedia + std::to_string(number) + (extension.size() <= kLongestExtension ? extension : "");
}

Status write(const ProjectStore& store, const std::string& id, const std::string& path, Progress& progress) {
    timeline::Project project;
    if (Status status = store.load(id, project); !status.ok()) return status;
    const std::set<timeline::AssetId> used = usedBy(project);
    std::erase_if(project.assets, [&used](const timeline::Asset& asset) { return !used.contains(asset.id); });
    std::vector<std::pair<std::string, std::string>> media;  // name and path
    int64_t all = 1, done = 0;
    for (timeline::Asset& asset : project.assets) {
        const std::string name = numbered(media.size() + 1, asset.path);
        // One that is missing here stays missing there, and the rest goes on.
        if (files::exists(asset.path)) {
            all += files::sizeOf(asset.path);
            media.emplace_back(name, asset.path);
        }
        asset.path = name;
    }
    std::error_code error;
    const auto room = std::filesystem::space(std::filesystem::path(path).parent_path(), error);
    if (!error && room.available < static_cast<std::uintmax_t>(all)) return Status::failure("There is not enough room for a copy of the files: " + std::to_string(all / 1'000'000) + " MB");

    TarWriter tar(path);
    if (Status status = tar.add(kProject, toJson(project)); !status.ok()) return status;
    if (const std::string cover = store.coverPath(id); files::exists(cover) && files::sizeOf(cover) <= kLargestCover) {
        if (Status status = tar.addFile(kCover, cover, [](int64_t) { return true; }); !status.ok()) return status;
    }
    for (const auto& [name, from] : media) {
        const Status status = tar.addFile(name, from, [&](int64_t bytes) {
            done += bytes;
            progress.report(static_cast<double>(done) / static_cast<double>(all));
            return !progress.cancelled();
        });
        if (!status.ok()) return status;
    }
    return tar.finish();
}

Status readInto(ProjectStore& store, const std::string& id, TarReader& tar, const timeline::Project& project, int64_t all, Progress& progress) {
    std::set<std::string> wanted;
    for (const timeline::Asset& asset : project.assets) wanted.insert(asset.path);
    int64_t done = 0;
    while (const auto entry = tar.next()) {
        done += entry->size;
        const std::string file = files::nameOf(entry->name);
        const bool isCover = entry->name == kCover && entry->size <= kLargestCover;
        // Exactly as this program names them. Each is taken once.
        const bool isMedia = entry->name == kMedia + file && file == files::safeName(file) && wanted.erase(entry->name) == 1;
        if (!entry->isFile || !(isCover || isMedia)) continue;
        int64_t here = done - entry->size;
        const Status status = tar.extract(isCover ? store.coverPath(id) : files::join(store.mediaFolder(id), file), [&](int64_t bytes) {
            here += bytes;
            progress.report(static_cast<double>(here) / static_cast<double>(all));
            return !progress.cancelled();
        });
        if (!status.ok()) return status;
    }
    return tar.failed() ? Status::failure("This project file is damaged or was not copied to its end") : Status::success();
}

}  // namespace

Status packProject(const ProjectStore& store, const std::string& id, const std::string& path, Progress& progress) {
    Status status = write(store, id, path, progress);
    if (!status.ok()) std::remove(path.c_str());
    return status;
}

Status unpackProject(ProjectStore& store, const std::string& path, Progress& progress, std::string& id) {
    TarReader tar(path);
    const auto first = tar.next();
    const std::optional<std::string> json = first && first->isFile && first->name == kProject ? tar.read(kLargestProject) : std::nullopt;
    if (!json) return Status::failure("This is not a Kortavo project");
    timeline::Project project;
    if (Status status = fromJson(*json, project); !status.ok()) return status;
    if (Status status = store.create(project, id); !status.ok()) return status;
    Status status = readInto(store, id, tar, project, std::max<int64_t>(files::sizeOf(path), 1), progress);
    if (!status.ok()) (void)store.remove(id);
    return status;
}

}  // namespace kortavo::storage
