#include "studio/importer.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "base/files.h"
#include "edit/operations.h"
#include "model/model_file.h"

namespace kortavo::studio {
namespace {

using timeline::Asset;
using timeline::AssetKind;
using timeline::ClipId;

constexpr Micros kBodyTime = 5 * kSecond;

struct Shape {
    int width, height;
};
constexpr std::array<Shape, 6> kShapes{{{9, 16}, {16, 9}, {1, 1}, {4, 5}, {4, 3}, {3, 4}}};

// A new project takes the shape of its first picture, or the nearest of the usual ones.
void shapeAfter(timeline::Project& project, const Asset& asset) {
    if (asset.width <= 0 || asset.height <= 0) return;
    const double wanted = std::log(static_cast<double>(asset.width) / asset.height);
    double nearest = 1e9;
    for (const Shape& shape : kShapes) {
        const double distance = std::abs(wanted - std::log(static_cast<double>(shape.width) / shape.height));
        if (distance >= nearest) continue;
        nearest = distance;
        project.canvas.ratioWidth = shape.width;
        project.canvas.ratioHeight = shape.height;
    }
}

Status dress(timeline::Project& project, ClipId body, timeline::AssetId picture) {
    timeline::Clip* clip = project.clip(body);
    auto* model = clip == nullptr ? nullptr : clip->as<timeline::ModelContent>();
    if (model == nullptr) return Status::failure("There is nothing to put the picture on");
    model->picture = picture;
    return Status::success();
}

// What a file is, 3D files included.
Status look(media::MediaLibrary& library, const std::string& path, ImportAs as, Asset& asset) {
    if (as != ImportAs::Body) return library.probe(path, asset);
    model::Mesh mesh;
    asset.kind = AssetKind::Model;
    return model::load(path, mesh);
}

Status place(timeline::Project& project, const std::vector<Asset>& assets, ImportAs as, bool takesShape, Micros at, ClipId replaced, ClipId& last) {
    if (takesShape && as == ImportAs::Main && project.main().clips.empty() && !assets.empty()) shapeAfter(project, assets.front());
    for (const Asset& asset : assets) {
        const timeline::AssetId id = edit::addAsset(project, asset);
        switch (as) {
            case ImportAs::Replacement: return edit::replaceMedia(project, last = replaced, id);
            case ImportAs::Main:
                last = asset.kind == AssetKind::Audio ? edit::addMedia(project, id, at) : edit::insertIntoMain(project, id, at);
                break;
            case ImportAs::Skin: return dress(project, last = replaced, id);
            case ImportAs::Body: last = edit::addClip(project, timeline::ModelContent{.form = "", .asset = id}, at, kBodyTime); break;
            case ImportAs::Overlay:
            case ImportAs::Sound: last = edit::addMedia(project, id, at); break;
        }
        // The next one follows this one.
        if (const timeline::Clip* clip = project.clip(last)) at = clip->end();
    }
    return Status::success();
}

}  // namespace

void importFiles(Session& session, Worker& worker, std::vector<PickedFile> files, ImportAs as) {
    if (files.empty()) return;
    session.pause();
    struct Result {
        std::vector<Asset> assets;
        std::string problem;
    };
    auto result = std::make_shared<Result>();
    Tools& tools = session.tools();
    const std::string folder = tools.store.mediaFolder(session.id());

    auto work = [files = std::move(files), folder, as, result, &tools](Progress& progress) {
        for (size_t i = 0; i < files.size(); i++) {
            const std::string path = files::freePath(folder, files::safeName(files[i].name));
            progress.beginPart(static_cast<double>(i) / static_cast<double>(files.size()), static_cast<double>(i + 1) / static_cast<double>(files.size()),
                               (files.size() > 1 ? std::to_string(i + 1) + " of " + std::to_string(files.size()) + ": " : "Copying ") + files[i].name);
            Status status = tools.phone.copy(files[i].source, path, progress);
            Asset asset;
            if (status.ok()) status = look(tools.library, path, as, asset);
            if (status.ok() && as == ImportAs::Skin && asset.kind == AssetKind::Audio) status = Status::failure("This file has no picture");
            if (status.ok() && as == ImportAs::Sound && !asset.hasAudio) status = Status::failure("This file has no sound");
            if (status.ok()) {
                // Of a video chosen as music, only the sound is taken.
                if (as == ImportAs::Sound) asset.kind = AssetKind::Audio;
                asset.path = path;
                asset.name = files[i].name;
                result->assets.push_back(std::move(asset));
            } else {
                std::remove(path.c_str());
                if (!status.wasCancelled()) result->problem = files[i].name + ": " + status.message();
            }
            progress.report(1);
            if (progress.cancelled()) break;
        }
        return Status::success();
    };
    worker.run("Importing", std::move(work), [&session, as, result](const Status&) {
        ClipId last = ClipId::None;
        const Micros at = session.playhead();
        const ClipId replaced = session.selection();
        if (!result->assets.empty() && session.change(edit::Editor::Change([&](timeline::Project& project) { return place(project, result->assets, as, session.tools().preferences.get().formatOfFirst, at, replaced, last); }))) {
            if (as != ImportAs::Main) session.select(last);
        }
        if (!result->problem.empty()) session.say(result->problem);
    });
}

bool addRecording(Session& session, const std::string& path, Micros at) {
    Asset asset;
    if (const Status status = session.tools().library.probe(path, asset); !status.ok()) {
        session.say(status);
        return false;
    }
    asset.name = files::nameOf(path);
    ClipId added = ClipId::None;
    const bool done = session.change([&](timeline::Project& project) { added = edit::addMedia(project, edit::addAsset(project, asset), at); });
    if (done) session.select(added);
    return done;
}

}  // namespace kortavo::studio
