#include "studio/stage.h"

#include <algorithm>

namespace kortavo::studio {
namespace {

constexpr Micros kAhead = kSecond * 8 / 10;  // a phone needs about half of that to open a video

std::vector<render::NeededFrame> comingUp(const timeline::Project& project, Micros time);

bool isInside(const timeline::GroupContent& group, timeline::ClipId id) {
    bool found = false;
    timeline::forEachClip(group.tracks, [&](const timeline::Clip& clip) { found |= clip.id == id; });
    return found;
}

void comingInside(const timeline::Project& project, const timeline::Clip& clip, const timeline::GroupContent& group, Micros time, std::vector<render::NeededFrame>& coming) {
    timeline::Project inside;
    inside.canvas = project.canvas;
    inside.assets = project.assets;
    inside.tracks = group.tracks;
    const std::vector<render::NeededFrame> more = comingUp(inside, time - clip.start + group.start);
    coming.insert(coming.end(), more.begin(), more.end());
}

// What the clips that begin soon show first, so that their decoders are ready.
std::vector<render::NeededFrame> comingUp(const timeline::Project& project, Micros time) {
    std::vector<render::NeededFrame> coming;
    for (const timeline::Track& track : project.tracks) {
        if (track.kind == timeline::TrackKind::Audio) continue;
        const timeline::Clip* before = nullptr;
        for (const timeline::Clip& clip : track.clips) {
            // A transition shows the clip half of its length early.
            const Micros early = before != nullptr && !before->transition.id.empty() ? before->transitionTime / 2 : 0;
            before = &clip;
            const Micros first = clip.start - early;
            const auto* group = clip.as<timeline::GroupContent>();
            if ((clip.as<timeline::MediaContent>() == nullptr && group == nullptr) || first > time + kAhead) continue;
            if (group != nullptr && clip.covers(time)) comingInside(project, clip, *group, time, coming);
            if (first <= time) continue;
            for (const render::NeededFrame& needed : render::neededFrames(render::planFrame(project, first))) {
                if (needed.clip == clip.id || (group != nullptr && isInside(*group, needed.clip))) coming.push_back(needed);
            }
        }
    }
    return coming;
}

// Light ones are for a preview that is fluent; who wants it sharp gets the originals.
engine::LightCopies::Wanted wantedBy(const storage::Preferences& preferences) {
    using Preview = storage::Preferences::Preview;
    using Wanted = engine::LightCopies::Wanted;
    return preferences.preview == Preview::Sharp ? Wanted::None : preferences.preview == Preview::Smooth ? Wanted::ForAll : Wanted::ForLargeOnes;
}

}  // namespace

Stage::Stage(const Tools& tools, std::string folder)
    : graphics_(tools.graphics), preferences_(tools.preferences), copies_({tools.library, tools.writers, tools.graphics}, std::move(folder), tools.wake),
      frames_(tools.library, tools.wake, [this](const timeline::Asset& asset) { return copies_.fileOf(asset); }) {}

void Stage::leave() {
    copies_.hold(true);
    frames_.closeAll();
}

void Stage::rest() {
    copies_.stop();
    frames_.forgetAll();
}

bool Stage::isReady(const timeline::Project& project, Micros time) {
    frames_.request(project, render::planFrame(project, time), comingUp(project, time));
    return frames_.settled();
}

unsigned Stage::paint(const timeline::Project& project, Micros time, int width, int height) {
    if (!painter_) painter_ = graphics_.makePainter();
    copies_.want(wantedBy(preferences_.get()));
    const render::FramePlan plan = render::planFrame(project, time);
    frames_.request(project, plan, comingUp(project, time));
    painter_->paint(plan, frames_, width, height);
    return painter_->texture();
}

const std::vector<render::Outline>& Stage::outlines() const {
    static const std::vector<render::Outline> none;
    return painter_ ? painter_->outlines() : none;
}

}  // namespace kortavo::studio
