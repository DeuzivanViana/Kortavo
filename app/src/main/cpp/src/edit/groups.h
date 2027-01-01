// Clips that become one, and the way into them. Inside, a group is edited as a project of its own, so everything that can
// be done to a project can be done there.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "base/status.h"
#include "edit/placement.h"

namespace kortavo::edit {

// From the outermost group to the innermost.
using GroupPath = std::vector<ClipId>;

// Makes one clip of these, in the place of the topmost, with everything where it was. Clips of the main track must follow
// each other: the group stays there then, as long as they are.
Status makeGroup(Project& project, const std::vector<ClipId>& clips, const std::string& name, ClipId* made = nullptr);
// The clips come back out, moved, sized, turned and faded as the group was. What else was done to it goes.
Status ungroup(Project& project, ClipId id);
void renameGroup(Project& project, ClipId id, const std::string& name);
// "Group 1", or the next number that is free.
std::string nextGroupName(const Project& project);

// What is in the group, as a project with the same files. Nothing when there is no such group (any more).
std::optional<Project> openGroup(const Project& project, const GroupPath& path);
// Puts it back. A group that was seen whole stays so when it got longer or shorter, as far as there is room.
void closeGroup(Project& project, const GroupPath& path, Project inside);

// The time in the group for one outside, and back.
Micros timeInside(const Clip& group, Micros outside);
Micros timeOutside(const Clip& group, Micros inside);

// New ids for all that is inside of a copy. What was pinned to a clip in it is pinned to the copy of that clip.
void renumber(Project& project, Clip& clip);

}  // namespace kortavo::edit
