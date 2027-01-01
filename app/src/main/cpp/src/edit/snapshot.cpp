#include "edit/snapshot.h"

#include <unordered_map>
#include <utility>

namespace kortavo::edit {

Snapshot::Snapshot(timeline::Project project, const Snapshot* before) : frame_(std::move(project)) {
    std::unordered_map<timeline::ClipId, const std::shared_ptr<const timeline::Clip>*> known;
    if (before != nullptr) {
        for (const std::vector<Placed>& track : before->clips_) {
            for (const Placed& placed : track) known.emplace(placed.clip->id, &placed.clip);
        }
    }
    clips_.reserve(frame_.tracks.size());
    for (timeline::Track& track : frame_.tracks) {
        std::vector<Placed>& placed = clips_.emplace_back();
        placed.reserve(track.clips.size());
        for (timeline::Clip& clip : track.clips) {
            const Micros start = std::exchange(clip.start, 0);
            const auto same = known.find(clip.id);
            if (same != known.end() && **same->second == clip) {
                placed.push_back({start, *same->second});
                continue;
            }
            placed.push_back({start, std::make_shared<const timeline::Clip>(std::move(clip))});
            own_++;
        }
        track.clips = std::vector<timeline::Clip>();  // the room for them goes too
    }
}

timeline::Project Snapshot::project() const {
    timeline::Project project = frame_;
    for (size_t i = 0; i < clips_.size(); i++) {
        std::vector<timeline::Clip>& clips = project.tracks[i].clips;
        clips.reserve(clips_[i].size());
        for (const Placed& placed : clips_[i]) clips.emplace_back(*placed.clip).start = placed.start;
    }
    return project;
}

}  // namespace kortavo::edit
