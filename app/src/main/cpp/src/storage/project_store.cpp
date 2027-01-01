#include "storage/project_store.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <set>

#include "base/files.h"
#include "storage/project_digest.h"
#include "storage/project_json.h"

namespace kortavo::storage {
namespace {

namespace fs = std::filesystem;

constexpr char kProjectFile[] = "project.json", kMedia[] = "media", kPreviews[] = "previews", kCover[] = "cover.png", kExports[] = "exports", kDigest[] = "summary.json";

std::time_t toTime(fs::file_time_type time) {
    // C++20's clock_cast is missing in the C++ library of Android.
    const auto age = fs::file_time_type::clock::now() - time;
    return std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() - std::chrono::duration_cast<std::chrono::system_clock::duration>(age));
}

// Where a project file says something is, in the folder of the project. A file from somebody else may name any place of the
// phone: what leads out is looked for among the media instead.
std::string insideProject(const std::string& path) {
    const fs::path plain = fs::path(path).lexically_normal();
    const bool leadsOut = plain.empty() || plain.is_absolute() || *plain.begin() == "..";
    return (leadsOut ? fs::path(kMedia) / plain.filename() : plain).string();
}

// Of all files in a folder and the folders in it. What goes away meanwhile does not count.
int64_t sizeOfFolder(const std::string& path) {
    int64_t size = 0;
    std::error_code error;
    for (fs::recursive_directory_iterator at(path, fs::directory_options::skip_permission_denied, error), end; !error && at != end; at.increment(error)) {
        std::error_code unknown;
        if (!at->is_regular_file(unknown)) continue;
        const auto bytes = at->file_size(unknown);
        if (!unknown) size += static_cast<int64_t>(bytes);
    }
    return size;
}

Status emptyFolder(const std::string& path) {
    bool failed = false;
    for (const std::string& entry : files::entriesOf(path)) {
        std::error_code error;
        fs::remove_all(entry, error);
        failed |= static_cast<bool>(error);
    }
    return failed ? Status::failure("Some files could not be deleted") : Status::success();
}

}  // namespace

ProjectStore::ProjectStore(std::string root) : root_(std::move(root)) {
    std::error_code error;
    fs::create_directories(root_, error);
}

std::string ProjectStore::folder(const std::string& id) const { return files::join(root_, id); }
std::string ProjectStore::mediaFolder(const std::string& id) const { return files::join(folder(id), kMedia); }
std::string ProjectStore::previewFolder(const std::string& id) const { return files::join(folder(id), kPreviews); }
std::string ProjectStore::coverPath(const std::string& id) const { return files::join(folder(id), kCover); }

std::string ProjectStore::exportFolder() const {
    const std::string path = files::join(root_, kExports);
    std::error_code error;
    fs::create_directories(path, error);
    return path;
}

ProjectSize ProjectStore::sizeOf(const std::string& id) const {
    const int64_t all = sizeOfFolder(folder(id));
    ProjectSize size{sizeOfFolder(mediaFolder(id)), sizeOfFolder(previewFolder(id)), 0};
    size.rest = std::max<int64_t>(all - size.media - size.previews, 0);
    return size;
}

int64_t ProjectStore::sizeOfExports() const { return sizeOfFolder(files::join(root_, kExports)); }

int64_t ProjectStore::freeSpace() const {
    std::error_code error;
    const fs::space_info space = fs::space(root_, error);
    return error ? 0 : static_cast<int64_t>(space.available);
}

Status ProjectStore::clearPreviews(const std::string& id) const { return emptyFolder(previewFolder(id)); }
Status ProjectStore::clearExports() const { return emptyFolder(files::join(root_, kExports)); }

std::vector<ProjectSummary> ProjectStore::list() const {
    std::vector<ProjectSummary> projects;
    std::error_code error;
    for (const std::string& path : files::entriesOf(root_)) {
        const std::string file = files::join(path, kProjectFile), digest = files::join(path, kDigest);
        const auto changed = fs::last_write_time(file, error);
        if (error) continue;
        const std::string id = files::nameOf(path);
        const std::string stamp = stampOf(file);
        if (const std::optional<ProjectDigest> known = readDigest(digest, stamp)) {
            projects.push_back({id, known->name, known->duration, toTime(changed), coverPath(id), ""});
            continue;
        }
        timeline::Project project;
        // One that cannot be opened is listed too: what is not seen cannot be deleted, nor opened after an update.
        const Status status = load(id, project);
        if (status.ok()) writeDigest(digest, stamp, {project.name, project.duration()});
        else project.name = nameIn(files::read(file).value_or(""));
        if (project.name.empty() && !status.ok()) project.name = "Damaged project";
        projects.push_back({id, project.name, project.duration(), toTime(changed), coverPath(id), status.ok() ? "" : status.message()});
    }
    std::sort(projects.begin(), projects.end(), [](const auto& a, const auto& b) { return a.changed > b.changed; });
    return projects;
}

Status ProjectStore::create(const timeline::Project& project, std::string& id) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    id = files::nameOf(files::freePath(root_, std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count())));
    std::error_code error;
    fs::create_directories(mediaFolder(id), error);
    if (error) return Status::failure("Could not make the project: " + error.message());
    return save(id, project);
}

Status ProjectStore::load(const std::string& id, timeline::Project& project) const {
    const auto json = files::read(files::join(folder(id), kProjectFile));
    if (!json) return Status::failure("The project cannot be read");
    if (Status status = fromJson(*json, project); !status.ok()) return status;
    for (timeline::Asset& asset : project.assets) {
        asset.path = files::join(folder(id), insideProject(asset.path));
        for (timeline::Cutout& cutout : asset.cutouts) cutout.path = files::join(folder(id), insideProject(cutout.path));
    }
    return Status::success();
}

Status ProjectStore::save(const std::string& id, const timeline::Project& project) const {
    timeline::Project saved = project;
    const std::string inside = folder(id) + '/';
    for (timeline::Asset& asset : saved.assets) {
        if (asset.path.starts_with(inside)) asset.path.erase(0, inside.size());
        for (timeline::Cutout& cutout : asset.cutouts) {
            if (cutout.path.starts_with(inside)) cutout.path.erase(0, inside.size());
        }
    }
    const std::string file = files::join(folder(id), kProjectFile);
    if (Status status = files::writeToDisk(file, toJson(saved)); !status.ok()) return status;
    writeDigest(files::join(folder(id), kDigest), stampOf(file), {project.name, project.duration()});
    return Status::success();
}

Status ProjectStore::remove(const std::string& id) const {
    std::error_code error;
    fs::remove_all(folder(id), error);
    return error ? Status::failure("Could not delete the project: " + error.message()) : Status::success();
}

Status ProjectStore::duplicate(const std::string& id) const {
    timeline::Project project;
    if (Status status = load(id, project); !status.ok()) return status;
    const std::string copy = files::nameOf(files::freePath(root_, id));
    std::error_code error;
    fs::copy(folder(id), folder(copy), fs::copy_options::recursive, error);
    if (error) {
        fs::remove_all(folder(copy), error);
        return Status::failure("Could not copy the project: the storage may be full");
    }
    return rename(copy, project.name + " copy");
}

Status ProjectStore::rename(const std::string& id, const std::string& name) const {
    timeline::Project project;
    if (Status status = load(id, project); !status.ok()) return status;
    project.name = name;
    return save(id, project);
}

void ProjectStore::removeUnusedMedia(const std::string& id, const timeline::Project& project) const {
    std::set<std::string> used;
    for (const timeline::AssetId id : timeline::usedAssets(project)) {
        const timeline::Asset& asset = *project.asset(id);
        used.insert(files::nameOf(asset.path));
        for (const timeline::Cutout& cutout : asset.cutouts) used.insert(files::nameOf(cutout.path));
    }
    std::error_code error;
    for (const std::string& path : files::entriesOf(mediaFolder(id))) {
        if (files::exists(path) && !used.contains(files::nameOf(path))) fs::remove(path, error);
    }
    for (const std::string& path : files::entriesOf(previewFolder(id))) {
        // They are called like the file they belong to, and something more.
        const std::string name = files::nameOf(path);
        if (std::none_of(used.begin(), used.end(), [&name](const std::string& file) { return name.starts_with(file + '.'); })) fs::remove(path, error);
    }
}

}  // namespace kortavo::storage
