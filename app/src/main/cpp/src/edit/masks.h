// A mask as a path, whose every point the user can move.
#pragma once

#include "timeline/look.h"

namespace kortavo::edit {

// Makes it a free one. It gets the points of the form it has now, so nothing jumps; one that was formed before comes back.
void freeMask(timeline::MaskOf<timeline::Animated>& mask);

}  // namespace kortavo::edit
