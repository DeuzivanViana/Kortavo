// Things that were followed in a video, and layers that are pinned to them. What they do to a picture is worked out in
// render/frame_plan.h.
#pragma once

#include <functional>

#include "base/status.h"
#include "timeline/project.h"

namespace kortavo::edit {

// Gives a file something that was followed in it. `path` begins at size 1.
timeline::TargetId addTarget(timeline::Project& project, timeline::AssetId asset, float width, float height, timeline::TargetPath path);
// "Target 1", or the next one that is free.
std::string nextTargetName(const timeline::Project& project);
// From the beginning of `path` on it goes where that says, and before it stays as it was. `path` begins at size 1 with a
// box of this height.
void correctTarget(timeline::Project& project, timeline::TargetId id, float height, timeline::TargetPath path);
// Layers that were pinned to it are loose then.
void removeTarget(timeline::Project& project, timeline::TargetId id);

// The layer stays where it is seen now and goes along from here. `now`: where the target is on the canvas. Another target
// keeps what was chosen for the last one.
void pin(timeline::Clip& clip, timeline::TargetId target, timeline::ClipId video, const timeline::Spot& now, const timeline::Carry& before);
// It stays as it is seen now, `carry` being what the pin does at this moment.
void unpin(timeline::Clip& clip, const timeline::Carry& carry);
// Writes the way of the pin into keyframes, to change them by hand. `carryAt` is asked for moments of the clip.
void turnIntoKeys(timeline::Clip& clip, const std::function<timeline::Carry(Micros local)>& carryAt);

}  // namespace kortavo::edit
