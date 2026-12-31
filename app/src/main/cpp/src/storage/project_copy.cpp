#include "storage/project_copy.h"

#include <fstream>
#include <set>
#include <vector>

#include "base/files.h"

namespace kortavo::storage {
namespace {

constexpr size_t kBlock = 1 << 20;

template <typename Step>
Status copyFile(const std::string& from, const std::string& to, const Step& step) {
    std::ifstream source(from, std::ios::binary);
    std::ofstream target(to, std::ios::binary | std::ios::trunc);
    if (!source || !target) return Status::failure(files::nameOf(from) + " could not be copied");
    std::vector<char> block(kBlock);
    while (source) {
        source.read(block.data(), static_cast<std::streamsize>(block.size()));
        if (source.gcount() == 0) break;
        if (!target.write(block.data(), source.gcount())) return Status::failure("The storage is full");
        if (!step(static_cast<int64_t>(source.gcount()))) return Status::cancelled();
    }
    target.close();
    if (source.bad()) return Status::failure(files::nameOf(from) + " cannot be read to its end");
    return target ? Status::success() : Status::failure("The storage is full");
}

Status copyFiles(const ProjectStore& from, const std::string& id, const ProjectStore& to, const std::string& copy, timeline::Project& project, Progress& progress) {
    int64_t all = 1, done = 0;
    for (const timeline::Asset& asset : project.assets) all += files::sizeOf(asset.path);
    if (to.freeSpace() < all) return Status::failure("There is not enough room for a copy of the files: " + std::to_string(all / 1'000'000) + " MB");
    for (timeline::Asset& asset : project.assets) {
        const std::string path = files::freePath(to.mediaFolder(copy), files::nameOf(asset.path));
        // One that is missing here stays missing there, and the rest goes on.
        if (files::exists(asset.path)) {
            const Status status = copyFile(asset.path, path, [&](int64_t bytes) {
                done += bytes;
                progress.count(done, all, Progress::Unit::Bytes);
                return !progress.cancelled();
            });
            if (!status.ok()) return status;
        }
        asset.path = path;
    }
    if (const std::string cover = from.coverPath(id); files::exists(cover)) (void)copyFile(cover, to.coverPath(copy), [](int64_t) { return true; });
    return progress.cancelled() ? Status::cancelled() : to.save(copy, project);
}

}  // namespace

Status copyProject(const ProjectStore& from, const std::string& id, ProjectStore& to, const std::string& name, Progress& progress, std::string& copy) {
    timeline::Project project;
    if (Status status = from.load(id, project); !status.ok()) return status;
    const std::set<timeline::AssetId> used = timeline::usedAssets(project);
    std::erase_if(project.assets, [&used](const timeline::Asset& asset) { return !used.contains(asset.id); });
    project.name = name;
    timeline::Project empty;
    empty.name = name;
    if (Status status = to.create(empty, copy); !status.ok()) return status;
    Status status = copyFiles(from, id, to, copy, project, progress);
    if (!status.ok()) (void)to.remove(copy);
    return status;
}

}  // namespace kortavo::storage
