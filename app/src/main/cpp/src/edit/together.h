// Numbers that only make sense together, such as a place in space: they get their keyframes at the same moments, so that
// changing one moment leaves the others as they are.
#pragma once

#include <span>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::edit {

using Numbers = std::vector<timeline::Animated*>;
// Where a camera or a layer is, and how it is turned; of a camera with its lens, of a layer with its size.
Numbers poseOf(timeline::Clip& clip);
// Only where: across, down, and into the depth.
Numbers placeOf(timeline::Clip& clip);

// Every moment one of them has a keyframe at, in order.
std::vector<Micros> keyTimes(std::span<timeline::Animated* const> numbers);

// Gives the numbers new values at `time`. When any of `all` moves already, those that change and stood still until now get
// keyframes wherever the others have some.
void setTogether(std::span<timeline::Animated* const> all, std::span<timeline::Animated* const> numbers, std::span<const float> values, Micros time);

// A keyframe of all of them, with the values they have there; or none any more.
void keyTogether(std::span<timeline::Animated* const> numbers, Micros time, bool on);

// Goes through the keyframes without stopping at each: the speed changes little by little, and is 0 only at both ends and
// where a number turns back.
void flow(std::span<timeline::Animated* const> numbers);

}  // namespace kortavo::edit
