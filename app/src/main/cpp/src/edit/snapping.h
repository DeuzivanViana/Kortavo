#pragma once

#include <optional>
#include <vector>

#include "edit/placement.h"

namespace kortavo::edit {

// Times worth stopping at: edges of clips, beats of the music, the playhead. Without those of `moving`.
std::vector<Micros> snapTargets(const Project& project, ClipId moving, Micros playhead);

struct Snap {
    Micros time;                    // where to go
    std::optional<Micros> target;   // what it stuck to, for a guide line
};

// The time, or the nearest target within `reach`.
Snap snap(const std::vector<Micros>& targets, Micros time, Micros reach);
// For a clip that moves: either of its edges may stick. `time` is the new start.
Snap snapClip(const std::vector<Micros>& targets, Micros start, Micros duration, Micros reach);
// For a clip that a finger moves over `track` or the one it is on now. The playhead and the free side of its neighbours
// there pull from twice as far as all the others, which are asked only when none of these is near.
Snap snapMoved(const Project& project, const Clip& clip, timeline::TrackId track, Micros playhead, Micros start, Micros reach);

}  // namespace kortavo::edit
