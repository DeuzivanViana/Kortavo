#include "studio/importer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <memory>

#include "base/files.h"
#include "edit/operations.h"
#include "edit/places.h"
#include "media/lut.h"
#include "media/model.h"
#include "model/bundle.h"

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
    project.canvas.asFirst = false;
}

Status dress(timeline::Project& project, ClipId body, timeline::AssetId picture) {
    timeline::Clip* clip = project.clip(body);
    auto* model = clip == nullptr ? nullptr : clip->as<timeline::ModelContent>();
    if (model == nullptr) return Status::failure("There is nothing to put the picture on");
    model->picture = picture;
    return Status::success();
}

Status color(timeline::Project& project, ClipId id, timeline::AssetId lut) {
    timeline::Clip* clip = project.clip(id);
    if (clip == nullptr) return Status::failure("There is nothing to give these colors to");
    clip->look.grading.lut = lut;
    return Status::success();
}

// What a file is, 3D files and LUTs included. `missing`: what those need and do not have.
Status look(media::MediaLibrary& library, const std::string& path, ImportAs as, Asset& asset, std::vector<std::string>& missing) {
    if (as == ImportAs::Lut) {
        media::LutPtr lut;
        asset.kind = AssetKind::Lut;
        return media::loadLut(path, lut);
    }
    if (as != ImportAs::Body) return library.probe(path, asset);
    media::ModelPtr model;
    asset.kind = AssetKind::Model;
    const Status status = media::loadModel(library, path, model);
    if (status.ok()) missing = model->missing;
    return status;
}

// Files that become one: a model and what it names. All others are alone.
using Bunch = std::vector<PickedFile>;

std::vector<Bunch> bunchesOf(std::vector<PickedFile> files, ImportAs as) {
    std::vector<Bunch> bunches;
    const auto isPart = [as](const PickedFile& file) { return as == ImportAs::Body && model::roleOf(file.name) == model::Role::Part; };
    Bunch parts;
    std::copy_if(files.begin(), files.end(), std::back_inserter(parts), isPart);
    for (PickedFile& file : files) {
        if (isPart(file)) continue;
        const bool isOpen = as == ImportAs::Body && model::roleOf(file.name) == model::Role::Open;
        Bunch& bunch = bunches.emplace_back(Bunch{std::move(file)});
        if (isOpen) bunch.insert(bunch.end(), parts.begin(), parts.end());
    }
    // Without a model each says itself that it is none.
    if (bunches.empty()) {
        for (PickedFile& part : parts) bunches.push_back({std::move(part)});
    }
    return bunches;
}

// Brings them into the folder, as one file. Nothing stays when it fails.
Status bring(Phone& phone, const Bunch& bunch, const std::string& folder, Progress& progress, std::string& path) {
    path = files::freePath(folder, files::safeName(bunch.front().name));
    if (bunch.size() == 1) return phone.copy(bunch.front().source, path, progress);
    std::vector<model::Member> members;
    Status status = Status::success();
    for (const PickedFile& file : bunch) {
        const std::string own = files::freePath(folder, files::safeName(file.name));
        members.push_back({file.name, own});
        if (status = phone.copy(file.source, own, progress); !status.ok()) break;
    }
    path = files::freePath(folder, files::stemOf(path) + ".tar");
    if (status.ok()) status = model::pack(members, path);
    for (const model::Member& member : members) std::remove(member.path.c_str());
    return status;
}

std::string toldMissing(const std::vector<std::string>& missing) {
    constexpr size_t kMost = 3;
    std::string names;
    for (size_t i = 0; i < std::min(missing.size(), kMost); i++) names += (i > 0 ? ", " : "") + missing[i];
    if (missing.size() > kMost) names += " and " + std::to_string(missing.size() - kMost) + " more";
    return "added without " + names + ". Choose these files together with the model, or a ZIP with everything";
}

Status place(timeline::Project& project, const std::vector<Asset>& assets, ImportAs as, Micros at, ClipId replaced, ClipId& last) {
    if (project.canvas.asFirst && as == ImportAs::Main && project.main().clips.empty() && !assets.empty()) shapeAfter(project, assets.front());
    for (const Asset& asset : assets) {
        const timeline::AssetId id = edit::addAsset(project, asset);
        switch (as) {
            case ImportAs::Replacement: return edit::replaceMedia(project, last = replaced, id);
            case ImportAs::Main:
                last = asset.kind == AssetKind::Audio ? edit::addMedia(project, id, at) : edit::insertIntoMain(project, id, at);
                break;
            case ImportAs::Skin: return dress(project, last = replaced, id);
            case ImportAs::Lut: return color(project, last = replaced, id);
            case ImportAs::Body: last = edit::addClip(project, timeline::ModelContent{.form = "", .asset = id}, at, kBodyTime); break;
            case ImportAs::Overlay:
            case ImportAs::Sound: last = edit::addMedia(project, id, at); break;
        }
        // The next one follows this one.
        if (const timeline::Clip* clip = project.clip(last)) at = clip->end();
    }
    return Status::success();
}

struct Imported {
    std::vector<Asset> assets;
    std::string problem;
};

// Brings the files into the project's folder and looks what they are; `then` runs on the thread of the screen.
void bringAll(Session& session, Worker& worker, std::vector<PickedFile> files, ImportAs as, std::function<void(Imported&)> then) {
    if (files.empty()) return;
    session.pause();
    auto result = std::make_shared<Imported>();
    Tools& tools = session.tools();
    const std::string folder = tools.store.mediaFolder(session.id());

    auto work = [bunches = bunchesOf(std::move(files), as), folder, as, result, &tools](Progress& progress) {
        for (size_t i = 0; i < bunches.size(); i++) {
            const std::string& name = bunches[i].front().name;
            progress.beginPart(static_cast<double>(i) / static_cast<double>(bunches.size()), static_cast<double>(i + 1) / static_cast<double>(bunches.size()),
                               (bunches.size() > 1 ? std::to_string(i + 1) + " of " + std::to_string(bunches.size()) + ": " : "Copying ") + name);
            std::string path;
            Status status = bring(tools.phone, bunches[i], folder, progress, path);
            Asset asset;
            std::vector<std::string> missing;
            if (status.ok()) status = look(tools.library, path, as, asset, missing);
            if (status.ok() && as == ImportAs::Skin && asset.kind == AssetKind::Audio) status = Status::failure("This file has no picture");
            if (status.ok() && as == ImportAs::Sound && !asset.hasAudio) status = Status::failure("This file has no sound");
            if (status.ok()) {
                // Of a video chosen as music, only the sound is taken.
                if (as == ImportAs::Sound) asset.kind = AssetKind::Audio;
                asset.path = path;
                asset.name = name;
                result->assets.push_back(std::move(asset));
                if (!missing.empty()) result->problem = name + " was " + toldMissing(missing);
            } else {
                std::remove(path.c_str());
                if (!status.wasCancelled()) result->problem = name + ": " + status.message();
            }
            progress.report(1);
            if (progress.cancelled()) break;
        }
        return Status::success();
    };
    worker.run("Importing", std::move(work), [result, then = std::move(then)](const Status&) { then(*result); });
}

}  // namespace

void importFiles(Session& session, Worker& worker, std::vector<PickedFile> files, ImportAs as) {
    bringAll(session, worker, std::move(files), as, [&session, as](const Imported& result) {
        ClipId last = ClipId::None;
        const Micros at = session.playhead();
        const ClipId replaced = session.selection();
        if (!result.assets.empty() && session.change(edit::Editor::Change([&](timeline::Project& project) { return place(project, result.assets, as, at, replaced, last); }))) {
            if (as != ImportAs::Main) session.select(last);
        }
        if (!result.problem.empty()) session.say(result.problem);
    });
}

void fillPlaces(Session& session, Worker& worker, std::vector<PickedFile> files, std::vector<edit::Place> places) {
    if (files.size() > places.size()) files.resize(places.size());
    bringAll(session, worker, std::move(files), ImportAs::Replacement, [&session, places = std::move(places)](Imported& result) {
        if (!result.assets.empty()) {
            session.change([&](timeline::Project& project) {
                for (size_t i = 0; i < result.assets.size(); i++) {
                    const Status status = edit::fillPlace(project, places[i], edit::addAsset(project, result.assets[i]));
                    if (!status.ok()) result.problem = result.assets[i].name + ": " + status.message();
                }
            });
        }
        if (!result.problem.empty()) session.say(result.problem);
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
