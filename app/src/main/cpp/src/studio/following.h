#pragma once

#include <vector>

#include "engine/target_follower.h"
#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// The clip whose video a new target for this layer is looked for in: the one of the main track at the playhead, or the
// topmost of the others. None when there is no video there. Without a layer, any will do.
timeline::ClipId videoBehind(const Session& session, timeline::ClipId layer);

struct Offer {
    timeline::TargetId target;
    timeline::ClipId video;
    std::string name;
};
// Everything that was followed in videos of what is being edited, except in the layer itself.
std::vector<Offer> targetsFor(const timeline::Project& project, timeline::ClipId layer);

// Where a video is at the playhead: the moment of its file.
Micros shownMoment(const Session& session, const timeline::Clip& video);

struct Following {
    timeline::ClipId video = timeline::ClipId::None;
    engine::Area area;                                       // at the playhead
    timeline::TargetId corrects = timeline::TargetId::None;  // from the playhead on; none: something new
    timeline::ClipId layer = timeline::ClipId::None;         // is pinned to it; none: nothing is
};
// Goes through the video in the background and keeps what it found.
void follow(Session& session, Worker& worker, const Following& what, std::function<void(timeline::TargetId)> done = {});

void pinTo(Session& session, timeline::ClipId layer, timeline::TargetId target, timeline::ClipId video);
void unpin(Session& session, timeline::ClipId layer);
// The middle of the layer goes to the middle of the target.
void putOnTarget(Session& session, timeline::ClipId layer);
void turnPinIntoKeys(Session& session, timeline::ClipId layer);
// The same pin for all captions of the track.
void pinWholeTrack(Session& session, timeline::ClipId caption);

}  // namespace kortavo::studio
