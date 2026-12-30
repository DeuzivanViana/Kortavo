#include "studio/portable.h"

#include <cstdio>
#include <filesystem>
#include <memory>

#include "base/files.h"
#include "storage/project_package.h"

namespace kortavo::studio {
namespace {

// They are as large as the videos in them, and the user has them elsewhere by now.
void forgetPackages(const std::string& folder) {
    std::error_code error;
    std::vector<std::filesystem::path> old;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (entry.path().extension() == storage::kPackageExtension) old.push_back(entry.path());
    }
    for (const auto& path : old) std::filesystem::remove(path, error);
}

}  // namespace

void packProject(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&, const std::string& path)> done) {
    const std::string folder = tools.store.exportFolder();
    forgetPackages(folder);
    const std::string path = files::join(folder, files::safeName((name.empty() ? "Project" : name) + storage::kPackageExtension));
    worker.run(
        "Packing the project", [&store = tools.store, id, path](Progress& progress) { return storage::packProject(store, id, path, progress); },
        [path, done = std::move(done)](const Status& status) { done(status, path); });
}

void openPackage(Tools& tools, Worker& worker, const PickedFile& file, std::function<void(const Status&, const std::string& id)> done) {
    const std::string path = files::freePath(tools.store.exportFolder(), "incoming.tar");
    auto id = std::make_shared<std::string>();
    worker.run(
        "Opening the project",
        [&store = tools.store, &phone = tools.phone, source = file.source, path, id](Progress& progress) {
            progress.beginPart(0, 0.5, "1 of 2: copying the file");
            Status status = phone.copy(source, path, progress);
            progress.beginPart(0.5, 1, "2 of 2: taking the project out");
            if (status.ok()) status = storage::unpackProject(store, path, progress, *id);
            std::remove(path.c_str());
            return status;
        },
        [id, done = std::move(done)](const Status& status) { done(status, *id); });
}

}  // namespace kortavo::studio
