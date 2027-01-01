#pragma once

#include <memory>
#include <vector>

#include "timeline/project.h"

namespace kortavo::edit {

// A project as it was, for the history. A clip that is the same in the snapshot made before is there once for both, also
// when it only moved, so many steps of a long project take little more memory than one.
class Snapshot {
public:
    // `before`: the nearest other one, if any.
    Snapshot(timeline::Project project, const Snapshot* before);

    timeline::Project project() const;
    // How many clips it shares with none that was there before.
    size_t ownClips() const { return own_; }

private:
    struct Placed {
        Micros start;
        std::shared_ptr<const timeline::Clip> clip;  // as if it began at 0
    };

    timeline::Project frame_;                // all but the clips
    std::vector<std::vector<Placed>> clips_;  // of each track
    size_t own_ = 0;
};

}  // namespace kortavo::edit
