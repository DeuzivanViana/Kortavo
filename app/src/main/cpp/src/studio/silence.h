#pragma once

#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Takes the parts out in which nobody speaks: of the clip `only`, on any track, which alone is listened to, or without one
// of the main track. One step to undo.
void cutSilences(Session& session, Worker& worker, timeline::ClipId only = timeline::ClipId::None);

}  // namespace kortavo::studio
