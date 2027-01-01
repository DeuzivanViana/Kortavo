// Numbers that only make sense together, such as a place in space: they get their keyframes at the same moments, so that
// changing one moment leaves the others as they are.
#pragma once

#include <optional>
#include <span>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::edit {

using Numbers = std::vector<timeline::Animated*>;
// Where a camera or a layer is, and how it is turned; of a camera with its lens, of a layer with its size.
Numbers poseOf(timeline::Clip& clip);
// Those of a pose that may go in curves: not a size or a lens, which could swing below nothing.
Numbers bendingOf(timeline::Clip& clip);
// Only where: across, down, and into the depth.
Numbers placeOf(timeline::Clip& clip);

// Every moment one of them has a keyframe at, in order.
std::vector<Micros> keyTimes(std::span<timeline::Animated* const> numbers);

// Gives the numbers new values at `time`. When any of `all` moves already, those that change and stood still until now get
// keyframes wherever the others have some.
void setTogether(std::span<timeline::Animated* const> all, std::span<timeline::Animated* const> numbers, std::span<const float> values, Micros time);

// A keyframe of all of them, with the values they have there; or none any more.
void keyTogether(std::span<timeline::Animated* const> numbers, Micros time, bool on);

// How fast they go from the keyframe before `time` to the next one; without a time, all along.
void setEasing(std::span<timeline::Animated* const> numbers, std::optional<Micros> time, const timeline::Easing& easing);
// How they go through the two keyframes around `time`; without a time, through every one.
void setTurn(std::span<timeline::Animated* const> numbers, std::optional<Micros> time, timeline::Bend::Turn turn);
// Bends the way through the keyframe at `time` by one of its handles: `handle` is how far from it that is, for each of the
// numbers. The one on the other side turns along, so that the way has no corner. `all` are those they have their moments with.
void bendThrough(std::span<timeline::Animated* const> all, std::span<timeline::Animated* const> numbers, Micros time, bool out, std::span<const float> handle);

}  // namespace kortavo::edit
