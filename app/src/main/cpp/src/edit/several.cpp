#include "edit/several.h"

#include <algorithm>
#include <iterator>
#include <limits>

#include "edit/groups.h"
#include "edit/operations.h"

namespace kortavo::edit {
namespace {

bool isAmong(const std::vector<ClipId>& clips, ClipId id) { return std::find(clips.begin(), clips.end(), id) != clips.end(); }

// Clips on their way from one place to another, with the track they come from.
struct Loose {
    Clip clip;
    TrackKind kind;
    timeline::TrackId home;
};

void placeAll(Project& project, std::vector<Loose> loose) {
    for (Loose& one : loose) place(project, std::move(one.clip), one.kind, one.home);
    removeEmptyTracks(project);
}

// The main clip among `clips` that this one goes along with by itself.
const Clip* leaderOf(const Project& project, const std::vector<ClipId>& clips, const Clip& clip) {
    const Clip* under = project.follows(clip.id) ? project.clipAt(project.main(), clip.start) : nullptr;
    return under != nullptr && isAmong(clips, under->id) ? under : nullptr;
}

template <typename Do>
void forEachOver(const Project& project, const std::vector<ClipId>& clips, Do each) {
    for (const Track& track : project.tracks) {
        if (track.kind == TrackKind::Main) continue;
        for (const Clip& clip : track.clips) {
            if (isAmong(clips, clip.id)) each(track, clip);
        }
    }
}

// Moves those over the main track by the same time; none goes before the beginning.
void shift(Project& project, const std::vector<ClipId>& clips, Micros by) {
    Micros first = std::numeric_limits<Micros>::max();
    forEachOver(project, clips, [&](const Track&, const Clip& clip) { first = std::min(first, clip.start); });
    by = std::max(by, -first);
    std::vector<std::pair<ClipId, TrackKind>> moved;
    forEachOver(project, clips, [&](const Track& track, const Clip& clip) { moved.emplace_back(clip.id, track.kind); });
    std::vector<Loose> loose;  // all are off their tracks before the first is placed, so they do not block each other
    for (const auto& [id, kind] : moved) {
        const timeline::TrackId home = project.trackOf(id)->id;
        loose.push_back({take(project, id), kind, home});
        loose.back().clip.start += by;
    }
    placeAll(project, std::move(loose));
}

}  // namespace

void moveTogether(Project& project, const std::vector<ClipId>& clips, ClipId held, Micros start) {
    const Clip* leader = project.clip(held);
    if (leader == nullptr) return;
    const Micros before = leader->start;
    if (project.trackOf(held)->kind != TrackKind::Main) return shift(project, clips, start - before);

    std::vector<ClipId> alone;
    forEachOver(project, clips, [&](const Track&, const Clip& clip) {
        if (leaderOf(project, clips, clip) == nullptr) alone.push_back(clip.id);
    });
    changeMain(project, [&](Track& main) {
        const auto chosen = std::stable_partition(main.clips.begin(), main.clips.end(), [&](const Clip& clip) { return !isAmong(clips, clip.id); });
        std::vector<Clip> block(std::make_move_iterator(chosen), std::make_move_iterator(main.clips.end()));
        main.clips.erase(chosen, main.clips.end());
        // The others are still where they were, with holes where these were.
        main.clips.insert(nearestCut(main, start), std::make_move_iterator(block.begin()), std::make_move_iterator(block.end()));
    });
    fitTransitions(project);
    shift(project, alone, project.clip(held)->start - before);
}

std::vector<ClipId> duplicateTogether(Project& project, const std::vector<ClipId>& clips) {
    std::vector<ClipId> made;
    std::vector<std::pair<ClipId, ClipId>> twins;  // a clip and its copy
    const auto copyOf = [&](const Clip& clip) {
        Clip copy = clip;
        copy.id = project.newId<ClipId>();
        copy.locked = false;  // it still has to find its place
        renumber(project, copy);
        made.push_back(copy.id);
        twins.emplace_back(clip.id, copy.id);
        return copy;
    };

    // Before anything moves: where each lies, from the main clip it goes with.
    struct Over {
        Loose copy;
        ClipId leader;
        Micros offset;
    };
    std::vector<ClipId> chosen;  // on the main track
    std::vector<Over> over;
    Micros from = std::numeric_limits<Micros>::max(), to = 0;
    for (const Track& track : project.tracks) {
        for (const Clip& clip : track.clips) {
            if (!isAmong(clips, clip.id)) continue;
            from = std::min(from, clip.start);
            to = std::max(to, clip.end());
            if (track.kind == TrackKind::Main) chosen.push_back(clip.id);
        }
    }
    const Project whole = project;
    forEachOver(whole, clips, [&](const Track& track, const Clip& clip) {
        const Clip* leader = leaderOf(whole, clips, clip);
        over.push_back({{copyOf(clip), track.kind, track.id}, leader == nullptr ? ClipId::None : leader->id, leader == nullptr ? 0 : clip.start - leader->start});
    });

    if (!chosen.empty()) {
        std::vector<Clip> block;
        for (const ClipId id : chosen) block.push_back(copyOf(*whole.clip(id)));
        changeMain(project, [&](Track& main) {
            const auto last = std::find_if(main.clips.begin(), main.clips.end(), [&](const Clip& clip) { return clip.id == chosen.back(); });
            last->transition = {};
            main.clips.insert(last + 1, std::make_move_iterator(block.begin()), std::make_move_iterator(block.end()));
        });
        fitTransitions(project);
    }
    std::vector<Loose> loose;
    for (Over& one : over) {
        const auto twin = std::find_if(twins.begin(), twins.end(), [&](const auto& pair) { return pair.first == one.leader; });
        if (twin == twins.end()) one.copy.clip.start += to - from;
        else one.copy.clip.start = project.clip(twin->second)->start + one.offset;
        loose.push_back(std::move(one.copy));
    }
    placeAll(project, std::move(loose));
    // A copy goes along with what moves in the copy of the video, when that was chosen too.
    for (const ClipId id : made) {
        Clip& copy = *project.clip(id);
        const auto twin = std::find_if(twins.begin(), twins.end(), [&](const auto& pair) { return copy.pin && pair.first == copy.pin.clip; });
        if (twin != twins.end()) copy.pin.clip = twin->second;
    }
    return made;
}

void lockTogether(Project& project, const std::vector<ClipId>& clips, bool locked) {
    for (const ClipId id : clips) {
        if (Clip* clip = project.clip(id)) clip->locked = locked;
    }
}

const timeline::Animated* levelOf(const Project& project, const Clip& clip, Level level) {
    const Track* track = project.trackOf(clip.id);
    if (track == nullptr) return nullptr;
    if (level == Level::Volume) return timeline::makesSound(project, clip) ? &clip.sound.volume : nullptr;
    const bool isPicture = track->kind != TrackKind::Audio && clip.as<timeline::EffectContent>() == nullptr && clip.as<timeline::CameraContent>() == nullptr;
    return isPicture ? &clip.look.transform.opacity : nullptr;
}

void setTogether(Project& project, const std::vector<ClipId>& clips, Level level, float value) {
    for (const ClipId id : clips) {
        Clip* clip = project.clip(id);
        if (clip == nullptr || levelOf(project, *clip, level) == nullptr) continue;
        timeline::Animated& number = level == Level::Volume ? clip->sound.volume : clip->look.transform.opacity;
        const float highest = number.highest();
        if (highest > 0) number.scale(value / highest);
        else number = value;
    }
}

}  // namespace kortavo::edit
