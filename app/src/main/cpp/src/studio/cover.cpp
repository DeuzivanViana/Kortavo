#include "studio/cover.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "base/files.h"
#include "engine/exporter.h"

namespace kortavo::studio {
namespace {

constexpr int kCoverHeight = 360, kStillSide = 1080;
constexpr Micros kCoverAt = kSecond;  // first pictures are often black

}  // namespace

Status paintCover(Tools& tools, const timeline::Project& project, const std::string& path) {
    const Pixels pixels = engine::paintStill(project, std::min(kCoverAt, project.duration() / 2), kCoverHeight, tools.library, tools.graphics);
    return pixels.empty() ? Status::failure("The picture could not be made") : tools.phone.savePicture(pixels, path);
}

void makeCover(Tools& tools, Worker& worker, const std::string& id, const timeline::Project& project) {
    if (project.duration() == 0) return;
    worker.run(
        "Cover", [&tools, id, project](Progress&) { return paintCover(tools, project, tools.store.coverPath(id)); }, [](const Status&) {});
}

void makeCover(Tools& tools, Worker& worker, const std::string& id) {
    worker.run(
        "Cover",
        [&tools, id](Progress&) {
            timeline::Project project;
            const Status status = tools.store.load(id, project);
            return status.ok() ? paintCover(tools, project, tools.store.coverPath(id)) : status;
        },
        [](const Status&) {});
}

void saveStill(Tools& tools, Worker& worker, const timeline::Project& project, Micros time, std::function<void(const Status&, const std::string&)> done) {
    auto place = std::make_shared<std::string>();
    worker.run(
        "Saving the picture",
        [&tools, project, time, place](Progress& progress) {
            progress.beginPart(0, 0.6, "Drawing it at full size");
            const float aspect = project.canvas.aspect();
            const int height = aspect >= 1 ? kStillSide : static_cast<int>(kStillSide / aspect);
            const Pixels pixels = engine::paintStill(project, time, height, tools.library, tools.graphics);
            if (pixels.empty()) return Status::failure("The picture could not be made");
            const std::string path = files::freePath(tools.store.exportFolder(), files::safeName((project.name.empty() ? "Picture" : project.name) + ".png"));
            progress.report(1);
            progress.beginPart(0.6, 1, "Writing the PNG");
            Status status = tools.phone.savePicture(pixels, path);
            if (status.ok()) status = tools.phone.publish(path, progress, *place);
            std::remove(path.c_str());
            return status;
        },
        [place, done = std::move(done)](const Status& status) { done(status, *place); });
}

}  // namespace kortavo::studio
