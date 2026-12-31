#include "studio/cutting_out.h"

#include <algorithm>
#include <memory>

#include "base/files.h"

namespace kortavo::studio {
namespace {

using timeline::Asset;
using timeline::AssetId;
using timeline::Cutout;
using timeline::MediaContent;

constexpr Micros kSlack = kSecond / 5;
constexpr Micros kAround = kSecond / 2;  // is looked at too: transitions show it

// The part of a file that a clip shows. Of a photo, all of it.
struct Part {
    const Asset* asset = nullptr;
    Micros from = 0, to = 0;
};

Part partOf(const timeline::Project& project, const timeline::Clip& clip) {
    const auto* media = clip.as<MediaContent>();
    const Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
    if (asset == nullptr || asset->kind == timeline::AssetKind::Audio || asset->kind == timeline::AssetKind::Model) return {};
    if (asset->kind == timeline::AssetKind::Image) return {asset, 0, 0};
    return {asset, media->sourceStart, std::min(media->sourceStart + timeline::sourceLength(*media, clip.duration), asset->duration)};
}

void keep(Session& session, timeline::ClipId id, AssetId file, const Cutout* found) {
    session.change([&](timeline::Project& project) {
        if (timeline::Clip* clip = project.clip(id)) clip->look.cutOut.on = true;
        if (found == nullptr) return;
        for (Asset& asset : project.assets) {
            if (asset.id != file) continue;
            // The new one knows better all that it knows.
            std::erase_if(asset.cutouts, [found](const Cutout& old) { return old.from >= found->from && old.to <= found->to; });
            asset.cutouts.push_back(*found);
        }
    });
}

}  // namespace

bool peopleKnown(const timeline::Project& project, const timeline::Clip& clip) {
    const Part part = partOf(project, clip);
    if (part.asset == nullptr) return false;
    // Several may know it together.
    Micros known = part.from;
    for (bool more = true; more && known + kSlack < part.to;) {
        more = false;
        for (const Cutout& cutout : part.asset->cutouts) {
            if (cutout.from > known + kSlack || cutout.to <= known) continue;
            known = cutout.to;
            more = true;
        }
    }
    return !part.asset->cutouts.empty() && known + kSlack >= part.to && (part.from < part.to || part.asset->kind == timeline::AssetKind::Image);
}

void cutPeopleOut(Session& session, Worker& worker, engine::CutOutDetail detail, bool anew) {
    const timeline::Clip* clip = session.selected();
    if (clip == nullptr) return;
    const Part part = partOf(session.project(), *clip);
    if (part.asset == nullptr) return;
    if (!anew && peopleKnown(session.project(), *clip)) return keep(session, clip->id, part.asset->id, nullptr);
    session.pause();
    Tools& tools = session.tools();
    const bool isPhoto = part.asset->kind == timeline::AssetKind::Image;
    auto found = std::make_shared<Cutout>();
    found->path = files::freePath(tools.store.mediaFolder(session.id()), files::stemOf(part.asset->path) + ".matte");
    found->from = isPhoto ? 0 : std::max<Micros>(part.from - kAround, 0);
    found->to = isPhoto ? 0 : std::max(std::min(part.to + kAround, part.asset->duration - 1), found->from);
    worker.run(
        "Cutting people out",
        [&tools, found, detail, file = *part.asset](Progress& progress) {
            progress.enter("Looking for people in each picture");
            return engine::findPeople(file, found->from, found->to, detail, found->path, tools.library, tools.graphics, progress);
        },
        [&session, life = session.life(), found, id = clip->id, file = part.asset->id](const Status& status) {
            if (life.expired()) return;
            if (!status.ok()) return session.say(status);
            keep(session, id, file, found.get());
        });
}

}  // namespace kortavo::studio
