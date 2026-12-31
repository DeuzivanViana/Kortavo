#pragma once

#include "engine/person_finder.h"
#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Whether it is known who is seen during all of the clip, a video or a photo.
bool peopleKnown(const timeline::Project& project, const timeline::Clip& clip);
// Takes away what is behind the people in the selected clip, after a look at every picture of it. `anew`: also when that is
// known already.
void cutPeopleOut(Session& session, Worker& worker, engine::CutOutDetail detail, bool anew = false);

}  // namespace kortavo::studio
