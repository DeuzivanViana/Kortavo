#pragma once

#include "edit/placement.h"

namespace kortavo::edit {

// The free time between a clip and the one before it on its track. None before the first: there is nothing to go to.
Micros gapBefore(const Project& project, ClipId id);
// Moves the clip back until it touches the one before it. The others stay where they are.
void closeGap(Project& project, ClipId id);

}  // namespace kortavo::edit
