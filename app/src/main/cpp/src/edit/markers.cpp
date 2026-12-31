#include "edit/markers.h"

#include <algorithm>

#include "edit/operations.h"
#include "edit/snapping.h"

namespace kortavo::edit {

std::optional<Micros> markerNear(const timeline::Project& project, Micros time, Micros reach) { return snap(project.markers, time, reach).target; }

void toggleMarker(timeline::Project& project, Micros time, Micros reach) {
    if (const auto near = markerNear(project, time, reach)) std::erase(project.markers, *near);
    else project.markers.insert(std::upper_bound(project.markers.begin(), project.markers.end(), time), time);
}

namespace {

const timeline::Track& trackOr(const timeline::Project& project, timeline::TrackId id) {
    const auto found = std::find_if(project.tracks.begin(), project.tracks.end(), [id](const timeline::Track& track) { return track.id == id; });
    return found == project.tracks.end() ? project.main() : *found;
}

}  // namespace

int cutAtMarkers(timeline::Project& project, timeline::TrackId track) {
    int cuts = 0;
    for (const Micros marker : project.markers) {
        const timeline::Clip* clip = project.clipAt(trackOr(project, track), marker);
        if (clip != nullptr && split(project, clip->id, marker).ok()) cuts++;
    }
    return cuts;
}

int fitToMarkers(timeline::Project& project, timeline::TrackId track) {
    constexpr Micros kShortest = kSecond / 5;  // nobody sees more pictures in a second
    int fitted = 0;
    std::vector<timeline::ClipId> ids;
    for (const timeline::Clip& clip : trackOr(project, track).clips) ids.push_back(clip.id);
    for (const timeline::ClipId id : ids) {
        const timeline::Clip& clip = *project.clip(id);
        const auto next = std::lower_bound(project.markers.begin(), project.markers.end(), clip.start + kShortest);
        if (next == project.markers.end()) break;
        const auto longest = timeline::longestFor(project, clip);
        if (longest && clip.start + *longest < *next) continue;
        trimEnd(project, id, *next);
        fitted++;
    }
    return fitted;
}

}  // namespace kortavo::edit
