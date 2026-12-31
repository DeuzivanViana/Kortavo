// What is done to several clips at once, as one change. Ids of clips that are gone are left out.
#pragma once

#include <vector>

#include "edit/placement.h"

namespace kortavo::edit {

// Moves all of them with one that a finger holds, whose new start is `start`. The distances between them stay. On the main
// track, which has no gaps, the chosen clips are put one after the other between those that surround `start`.
void moveTogether(Project& project, const std::vector<ClipId>& clips, ClipId held, Micros start);

// Copies after the last of them, as far from each other as they are. Returns the copies.
std::vector<ClipId> duplicateTogether(Project& project, const std::vector<ClipId>& clips);

void lockTogether(Project& project, const std::vector<ClipId>& clips, bool locked);

// Numbers that make sense for clips of any kind.
enum class Level { Volume, Opacity };
// Null when the clip has no such number: a picture is not loud.
const timeline::Animated* levelOf(const Project& project, const Clip& clip, Level level);
// Their highest value becomes `value`: keyframes keep their movement.
void setTogether(Project& project, const std::vector<ClipId>& clips, Level level, float value);

}  // namespace kortavo::edit
