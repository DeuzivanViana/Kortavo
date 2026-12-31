#include "studio/following.h"

#include <algorithm>
#include <memory>

#include "edit/pins.h"
#include "render/frame_plan.h"

namespace kortavo::studio {
namespace {

using timeline::Asset;
using timeline::Clip;
using timeline::ClipId;
using timeline::MediaContent;
using timeline::Project;
using timeline::TargetId;
using timeline::Track;
using timeline::TrackKind;

constexpr float kOftenLost = 0.25f;  // of the pictures: from there on the user is told

const Asset* videoOf(const Project& project, const Clip& clip) {
    const auto* media = clip.as<MediaContent>();
    const Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
    return asset != nullptr && asset->kind == timeline::AssetKind::Video ? asset : nullptr;
}

void pinIn(Project& project, ClipId layer, TargetId target, ClipId video, Micros time) {
    Clip* clip = project.clip(layer);
    if (clip == nullptr) return;
    const auto now = render::targetAt(project, target, video, time, clip->pin.calm);
    if (now) edit::pin(*clip, target, video, *now, render::carryAt(project, *clip, time));
}

// The playhead, inside of the clip.
Micros momentIn(const Session& session, const Clip& clip) { return clip.start + session.localTime(clip); }

float shareLost(const timeline::TargetPath& path) {
    const auto lost = std::count_if(path.spots.begin(), path.spots.end(), [](const timeline::Spot& spot) { return !spot.seen; });
    return static_cast<float>(lost) / static_cast<float>(std::max<size_t>(path.spots.size(), 1));
}

}  // namespace

ClipId videoBehind(const Session& session, ClipId layer) {
    const Project& project = session.project();
    ClipId found = ClipId::None;
    for (const Track& track : project.tracks) {
        const Clip* clip = track.hidden || track.kind == TrackKind::Audio ? nullptr : project.clipAt(track, session.playhead());
        if (clip == nullptr || clip->id == layer || videoOf(project, *clip) == nullptr) continue;
        if (track.kind == TrackKind::Main) return clip->id;
        found = clip->id;
    }
    return found;
}

std::vector<Offer> targetsFor(const Project& project, ClipId layer) {
    std::vector<Offer> offers;
    const Clip* own = project.clip(layer);
    const Asset* ownVideo = own == nullptr ? nullptr : videoOf(project, *own);
    for (const Track& track : project.tracks) {
        if (track.kind == TrackKind::Audio) continue;
        for (const Clip& clip : track.clips) {
            const Asset* asset = videoOf(project, clip);
            if (asset == nullptr || asset == ownVideo) continue;
            // A reversed file has those of the one it was made of.
            const Asset* found = asset->targets.empty() ? project.asset(asset->reversedOf) : asset;
            if (found == nullptr) continue;
            for (const timeline::Target& target : found->targets) {
                if (std::none_of(offers.begin(), offers.end(), [&](const Offer& offer) { return offer.target == target.id; })) offers.push_back({target.id, clip.id, target.name});
            }
        }
    }
    return offers;
}

Micros shownMoment(const Session& session, const Clip& video) { return timeline::sourceTimeAt(*video.as<MediaContent>(), session.localTime(video)); }

void follow(Session& session, Worker& worker, const Following& what, std::function<void(TargetId)> done) {
    const Clip* clip = session.project().clip(what.video);
    const Asset* asset = clip == nullptr ? nullptr : videoOf(session.project(), *clip);
    if (asset == nullptr) return;
    session.pause();
    const auto& media = *clip->as<MediaContent>();
    const Micros at = shownMoment(session, *clip), playhead = momentIn(session, *clip);
    Micros from = media.sourceStart, to = from + timeline::sourceLength(media, clip->duration);
    if (const timeline::Target* old = session.project().target(what.corrects); old != nullptr && old->path) {
        from = at;
        to = std::max(to, old->path->end());
    }
    auto path = std::make_shared<timeline::TargetPath>();
    Tools& tools = session.tools();
    worker.run(
        "Following the target",
        [&tools, path, what, at, from, to, video = *asset](Progress& progress) {
            progress.enter("Looking for it in each picture");
            return engine::followTarget(video, what.area, at, from, to, tools.library, tools.graphics, progress, *path);
        },
        [&session, life = session.life(), path, what, playhead, id = asset->id, done = std::move(done)](const Status& status) {
            if (life.expired()) return;
            if (!status.ok()) return session.say(status);
            const float lost = shareLost(*path);
            TargetId target = what.corrects;
            session.change([&](Project& project) {
                if (target == TargetId::None) target = edit::addTarget(project, id, what.area.width, what.area.height, std::move(*path));
                else edit::correctTarget(project, target, what.area.height, std::move(*path));
                if (what.layer != ClipId::None) pinIn(project, what.layer, target, what.video, playhead);
            });
            if (lost > kOftenLost) session.say("It was out of sight for " + std::to_string(static_cast<int>(lost * 100)) + "% of the clip. Go to where it is wrong and correct it from there");
            if (done) done(target);
        });
}

void pinTo(Session& session, ClipId layer, TargetId target, ClipId video) {
    const Clip* clip = session.project().clip(layer);
    if (clip == nullptr) return;
    const Micros time = momentIn(session, *clip);
    session.change([&](Project& project) { pinIn(project, layer, target, video, time); });
}

void unpin(Session& session, ClipId layer) {
    const Clip* clip = session.project().clip(layer);
    if (clip == nullptr || !clip->pin) return;
    const timeline::Carry carry = render::carryAt(session.project(), *clip, momentIn(session, *clip));
    session.change([&](Project& project) { edit::unpin(*project.clip(layer), carry); });
}

void putOnTarget(Session& session, ClipId layer) {
    const Clip* clip = session.project().clip(layer);
    if (clip == nullptr || !clip->pin) return;
    session.change([&, local = session.localTime(*clip)](Project& project) {
        Clip& changed = *project.clip(layer);
        changed.look.transform.x.set(local, changed.pin.from.x);
        changed.look.transform.y.set(local, changed.pin.from.y);
    });
}

void turnPinIntoKeys(Session& session, ClipId layer) {
    session.change([layer](Project& project) {
        const Project before = project;
        const Clip* pinned = before.clip(layer);
        if (pinned != nullptr) edit::turnIntoKeys(*project.clip(layer), [&](Micros local) { return render::carryAt(before, *pinned, pinned->start + local); });
    });
}

void pinWholeTrack(Session& session, ClipId caption) {
    session.change([caption](Project& project) {
        const Clip* clip = project.clip(caption);
        if (clip == nullptr) return;
        const timeline::Pin pin = clip->pin;
        for (Clip& other : project.trackOf(caption)->clips) other.pin = pin;
    });
}

}  // namespace kortavo::studio
