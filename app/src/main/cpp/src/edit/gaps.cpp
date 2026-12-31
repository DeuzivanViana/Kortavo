#include "edit/gaps.h"

#include <algorithm>

#include "edit/operations.h"

namespace kortavo::edit {

Micros gapBefore(const Project& project, ClipId id) {
    const Track* track = project.trackOf(id);
    if (track == nullptr) return 0;
    const auto clip = std::find_if(track->clips.begin(), track->clips.end(), [id](const Clip& one) { return one.id == id; });
    return clip == track->clips.begin() ? 0 : std::max<Micros>(clip->start - (clip - 1)->end(), 0);
}

void closeGap(Project& project, ClipId id) {
    if (const Micros gap = gapBefore(project, id); gap > 0) moveTo(project, id, project.clip(id)->start - gap);
}

}  // namespace kortavo::edit
