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

int cutAtMarkers(timeline::Project& project) {
    int cuts = 0;
    for (const Micros marker : project.markers) {
        const timeline::Clip* clip = project.clipAt(project.main(), marker);
        if (clip != nullptr && split(project, clip->id, marker).ok()) cuts++;
    }
    return cuts;
}

int fitToMarkers(timeline::Project& project) {
    constexpr Micros kShortest = kSecond / 5;  // nobody sees more pictures in a second
    int fitted = 0;
    std::vector<timeline::ClipId> ids;
    for (const timeline::Clip& clip : project.main().clips) ids.push_back(clip.id);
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
