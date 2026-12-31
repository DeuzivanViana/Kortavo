#include "edit/snapping.h"

#include <algorithm>
#include <cstdlib>

namespace kortavo::edit {
namespace {

constexpr Micros kStrong = 2;  // how much further the nearest things pull

// Either edge may stick, each to targets of its own.
Snap snapEdges(const std::vector<Micros>& forStart, const std::vector<Micros>& forEnd, Micros start, Micros duration, Micros reach) {
    const Snap left = snap(forStart, start, reach), right = snap(forEnd, start + duration, reach);
    const Micros byLeft = std::llabs(left.time - start), byRight = std::llabs(right.time - start - duration);
    // Nothing begins before the movie.
    if (right.target && right.time >= duration && (!left.target || byRight < byLeft)) return {right.time - duration, right.target};
    return left;
}

}  // namespace

std::vector<Micros> snapTargets(const Project& project, ClipId moving, Micros playhead) {
    std::vector<Micros> targets{0, playhead};
    targets.insert(targets.end(), project.markers.begin(), project.markers.end());
    for (const Track& track : project.tracks) {
        for (const Clip& clip : track.clips) {
            if (clip.id == moving) continue;
            targets.push_back(clip.start);
            targets.push_back(clip.end());
            const auto* media = clip.as<timeline::MediaContent>();
            if (media == nullptr) continue;
            for (const Micros beat : clip.sound.beats) {
                const Micros time = clip.start + static_cast<Micros>(timeline::localTimeOf(*media, static_cast<double>(beat)));
                if (clip.covers(time)) targets.push_back(time);
            }
        }
    }
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    return targets;
}

Snap snap(const std::vector<Micros>& targets, Micros time, Micros reach) {
    const auto next = std::lower_bound(targets.begin(), targets.end(), time);
    std::optional<Micros> best;
    if (next != targets.end()) best = *next;
    if (next != targets.begin() && (!best || time - *(next - 1) < *best - time)) best = *(next - 1);
    if (!best || std::llabs(*best - time) > reach) return {time, std::nullopt};
    return {*best, best};
}

Snap snapClip(const std::vector<Micros>& targets, Micros start, Micros duration, Micros reach) {
    return snapEdges(targets, targets, start, duration, reach);
}

Snap snapMoved(const Project& project, const Clip& clip, timeline::TrackId track, Micros playhead, Micros start, Micros reach) {
    const Track* now = project.trackOf(clip.id);
    std::vector<Micros> forStart{0, playhead}, forEnd{playhead};
    for (const Track& one : project.tracks) {
        if (one.id != track && &one != now) continue;
        for (const Clip& other : one.clips) {
            if (other.id == clip.id) continue;
            forStart.push_back(other.end());
            forEnd.push_back(other.start);
        }
    }
    std::sort(forStart.begin(), forStart.end());
    std::sort(forEnd.begin(), forEnd.end());
    const Snap strong = snapEdges(forStart, forEnd, start, clip.duration, reach * kStrong);
    return strong.target ? strong : snapClip(snapTargets(project, clip.id, playhead), start, clip.duration, reach);
}

}  // namespace kortavo::edit
