#include "edit/groups.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

#include "edit/operations.h"

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::GroupContent;
using timeline::Transform;

GroupContent& contentOf(Clip& clip) { return *clip.as<GroupContent>(); }
const GroupContent& contentOf(const Clip& clip) { return *clip.as<GroupContent>(); }

int depthOf(const Clip& clip) {
    int most = 0;
    if (const auto* group = clip.as<GroupContent>()) {
        for (const Track& track : group->tracks) {
            for (const Clip& inside : track.clips) most = std::max(most, depthOf(inside));
        }
        most++;
    }
    return most;
}

// Clips of the main track one after another, without a stranger in between.
bool followEachOther(const Track& main, const std::set<ClipId>& chosen) {
    int runs = 0;
    bool before = false;
    for (const Clip& clip : main.clips) {
        const bool now = chosen.contains(clip.id);
        runs += now && !before ? 1 : 0;
        before = now;
    }
    return runs <= 1;
}

// Not on the main track: what an effect changes and what a camera sees is only what is in the group with it.
TrackKind kindOf(const Project& project, const std::vector<ClipId>& clips) {
    TrackKind most = TrackKind::Audio;
    for (const ClipId id : clips) {
        const TrackKind kind = project.trackOf(id)->kind;
        if (kind == TrackKind::Main) return kind;
        if (kind == TrackKind::Audio) continue;
        const TrackKind place = kind == TrackKind::Text || kind == TrackKind::Caption ? TrackKind::Text : TrackKind::Overlay;
        most = most == TrackKind::Audio ? place : std::max(most, place);
    }
    return most;
}

// Two numbers that move together: at every moment one of them has a keyframe.
template <typename Change>
void changeBoth(Animated& x, Animated& y, Change change) {
    if (!x.isAnimated() && !y.isAnimated()) {
        const auto [toX, toY] = change(x.base(), y.base());
        x = toX;
        y = toY;
        return;
    }
    const Animated fromX = x, fromY = y;
    for (const Animated* from : {&fromX, &fromY}) {
        for (const timeline::Keyframe& key : from->keys()) {
            const auto [toX, toY] = change(fromX.at(key.at), fromY.at(key.at));
            x.addKey({key.at, toX, key.easing});
            y.addKey({key.at, toY, key.easing});
        }
    }
}
template <typename Change>
void changeOne(Animated& value, Change change) {
    if (!value.isAnimated()) {
        value = change(value.base());
        return;
    }
    for (const timeline::Keyframe& key : std::vector<timeline::Keyframe>(value.keys())) value.addKey({key.at, change(key.value), key.easing});
}

// What was done to the group as a whole, as it is at `at`, done to one of its clips.
void passOn(const Transform& group, Micros at, Clip& clip) {
    Transform& own = clip.look.transform;
    const float scale = group.scale.at(at), turn = group.rotation.at(at), angle = turn * std::numbers::pi_v<float> / 180, opacity = group.opacity.at(at);
    const float x = group.x.at(at), y = group.y.at(at);
    const float mirrorX = group.flipX ? -1.0f : 1.0f, mirrorY = group.flipY ? -1.0f : 1.0f;
    changeBoth(own.x, own.y, [&](float fromX, float fromY) {
        const float acrossX = fromX * scale * mirrorX, downY = fromY * scale * mirrorY;
        return std::pair{x + acrossX * std::cos(angle) - downY * std::sin(angle), y + acrossX * std::sin(angle) + downY * std::cos(angle)};
    });
    changeOne(own.scale, [&](float from) { return from * scale; });
    changeOne(own.rotation, [&](float from) { return from * mirrorX * mirrorY + turn; });
    changeOne(own.opacity, [&](float from) { return from * opacity; });
    if (clip.pin) {
        // What it is pinned to goes the same way.
        timeline::Spot& from = clip.pin.from;
        const float acrossX = from.x * scale * mirrorX, downY = from.y * scale * mirrorY;
        from = {x + acrossX * std::cos(angle) - downY * std::sin(angle), y + acrossX * std::sin(angle) + downY * std::cos(angle), from.size * scale, from.turn * mirrorX * mirrorY + turn, from.seen};
    }
    own.flipX ^= group.flipX;
    own.flipY ^= group.flipY;
}

void setLength(Project& project, ClipId id, Micros duration) { trimEnd(project, id, project.clip(id)->start + duration); }

}  // namespace

std::string nextGroupName(const Project& project) {
    std::set<std::string> names;
    timeline::forEachClip(project.tracks, [&](const Clip& clip) {
        if (const auto* group = clip.as<GroupContent>()) names.insert(group->name);
    });
    for (int number = 1;; number++) {
        if (std::string name = "Group " + std::to_string(number); !names.contains(name)) return name;
    }
}

Status makeGroup(Project& project, const std::vector<ClipId>& clips, const std::string& name, ClipId* made) {
    if (clips.empty() || std::any_of(clips.begin(), clips.end(), [&](ClipId id) { return project.clip(id) == nullptr; })) return Status::failure("Choose the layers of the group first");
    const std::set<ClipId> chosen(clips.begin(), clips.end());
    if (!followEachOther(project.main(), chosen)) return Status::failure("Main clips of a group must follow each other");
    for (const ClipId id : clips) {
        if (depthOf(*project.clip(id)) >= timeline::kDeepestGroup) return Status::failure("There are too many groups in each other");
    }
    const TrackKind kind = kindOf(project, clips);

    Micros from = project.clip(clips.front())->start, to = 0, mainFrom = -1, mainTo = 0;
    for (const ClipId id : clips) {
        const Clip& clip = *project.clip(id);
        from = std::min(from, clip.start);
        to = std::max(to, clip.end());
        if (project.trackOf(id)->kind != TrackKind::Main) continue;
        mainFrom = mainFrom < 0 ? clip.start : std::min(mainFrom, clip.start);
        mainTo = std::max(mainTo, clip.end());
    }
    const bool onMain = kind == TrackKind::Main;
    if (!onMain) {
        mainFrom = from;
        mainTo = to;
    }

    GroupContent group{name, {}, mainFrom - from};
    // The main track has no gaps: clips that something else comes before go over it.
    const bool keepsMain = onMain && mainFrom == from;
    group.tracks.push_back({.id = project.newId<timeline::TrackId>(), .kind = TrackKind::Main});
    timeline::Styled after;
    Micros afterTime = kSecond / 2;
    for (const Track& track : project.tracks) {
        Track inside{.id = project.newId<timeline::TrackId>(), .kind = track.kind, .clips = {}, .hidden = track.hidden, .muted = track.muted, .language = track.language};
        for (const Clip& clip : track.clips) {
            if (!chosen.contains(clip.id)) continue;
            inside.clips.push_back(clip);
            inside.clips.back().start -= from;
        }
        if (inside.clips.empty()) continue;
        if (track.kind == TrackKind::Main) {
            // The way to the clip after the group is now the group's.
            after = std::exchange(inside.clips.back().transition, {});
            afterTime = inside.clips.back().transitionTime;
            if (keepsMain) {
                group.tracks.front().clips = std::move(inside.clips);
                continue;
            }
            inside.kind = TrackKind::Overlay;
            for (Clip& clip : inside.clips) clip.transition = {};
        }
        group.tracks.push_back(std::move(inside));
    }

    Clip whole;
    whole.id = project.newId<ClipId>();
    whole.start = mainFrom;
    whole.duration = mainTo - mainFrom;
    whole.content = std::move(group);
    whole.transition = after;
    whole.transitionTime = afterTime;
    if (made != nullptr) *made = whole.id;
    timeline::TrackId home = timeline::TrackId::None;
    for (const Track& track : project.tracks) {
        if (track.kind == kind && std::any_of(track.clips.begin(), track.clips.end(), [&](const Clip& clip) { return chosen.contains(clip.id); })) home = track.id;
    }
    // Before anything moves along with the main clips, the others are off their tracks.
    for (const ClipId id : clips) {
        if (project.trackOf(id)->kind != TrackKind::Main) take(project, id);
    }
    if (onMain) {
        changeMain(project, [&](Track& main) {
            const auto first = std::find_if(main.clips.begin(), main.clips.end(), [&](const Clip& clip) { return chosen.contains(clip.id); });
            *first = std::move(whole);
            std::erase_if(main.clips, [&](const Clip& clip) { return chosen.contains(clip.id); });
        });
    } else {
        place(project, std::move(whole), kind, home);
    }
    removeEmptyTracks(project);
    return Status::success();
}

Status ungroup(Project& project, ClipId id) {
    const Clip* found = project.clip(id);
    if (found == nullptr || found->as<GroupContent>() == nullptr) return Status::failure("This is no group");
    const TrackKind home = project.trackOf(id)->kind;
    const Clip group = *found;
    const Micros first = contentOf(group).start, last = first + group.duration;

    std::vector<Clip> mains;
    std::vector<std::pair<Clip, Track>> others;  // and the track each was on
    for (const Track& track : contentOf(group).tracks) {
        for (Clip clip : track.clips) {
            if (clip.end() <= first || clip.start >= last) continue;
            if (clip.start < first) {
                const Micros cut = first - clip.start;
                dropStart(clip, cut);
                clip.start = first;
            }
            clip.duration = std::max(std::min(clip.end(), last) - clip.start, Micros{1});
            passOn(group.look.transform, 0, clip);
            clip.start = group.start + clip.start - first;
            if (track.kind == TrackKind::Main && home == TrackKind::Main) mains.push_back(std::move(clip));
            else others.emplace_back(std::move(clip), Track{.id = track.id, .kind = track.kind == TrackKind::Main ? TrackKind::Overlay : track.kind, .clips = {}, .hidden = track.hidden, .muted = track.muted, .language = track.language});
        }
    }
    if (home == TrackKind::Main && !mains.empty()) {
        mains.back().transition = group.transition;
        mains.back().transitionTime = group.transitionTime;
        changeMain(project, [&](Track& main) {
            const auto here = main.clips.erase(std::find_if(main.clips.begin(), main.clips.end(), [id](const Clip& clip) { return clip.id == id; }));
            main.clips.insert(here, std::make_move_iterator(mains.begin()), std::make_move_iterator(mains.end()));
        });
    } else {
        remove(project, id);
    }
    // Each finds the track it was on again, or gets one like it.
    for (auto& [clip, track] : others) {
        const auto same = std::find_if(project.tracks.begin(), project.tracks.end(), [&track = track](const Track& t) { return t.id == track.id; });
        const bool fits = same != project.tracks.end() && hasRoom(*same, clip.start, clip.end());
        if (fits || (track.language.empty() && !track.hidden && !track.muted && same != project.tracks.end())) {
            place(project, std::move(clip), track.kind, track.id);
            continue;
        }
        if (same != project.tracks.end()) track.id = project.newId<timeline::TrackId>();
        const auto after = std::find_if(project.tracks.begin(), project.tracks.end(), [kind = track.kind](const Track& t) { return t.kind > kind; });
        track.clips.push_back(std::move(clip));
        project.tracks.insert(after, std::move(track));
    }
    removeEmptyTracks(project);
    return Status::success();
}

void renameGroup(Project& project, ClipId id, const std::string& name) {
    if (Clip* clip = project.clip(id); clip != nullptr && clip->as<GroupContent>() != nullptr) contentOf(*clip).name = name;
}

// ---------------------------------------------------------------- inside

Micros timeInside(const Clip& group, Micros outside) { return outside - group.start + contentOf(group).start; }
Micros timeOutside(const Clip& group, Micros inside) { return inside - contentOf(group).start + group.start; }

std::optional<Project> openGroup(const Project& project, const GroupPath& path) {
    std::optional<Project> now = project;
    for (const ClipId id : path) {
        const Clip* clip = now->clip(id);
        const auto* group = clip == nullptr ? nullptr : clip->as<GroupContent>();
        if (group == nullptr) return std::nullopt;
        const Clip whole = *clip;
        std::vector<Micros> markers;
        for (const Micros marker : now->markers) {
            if (whole.covers(marker)) markers.push_back(timeInside(whole, marker));
        }
        now->tracks = contentOf(whole).tracks;
        now->markers = std::move(markers);
    }
    return now;
}

void closeGroup(Project& project, const GroupPath& path, Project inside) {
    if (path.empty()) {
        project = std::move(inside);
        return;
    }
    // The innermost first: into the project it is in, and that one into the next.
    const GroupPath outer(path.begin(), path.end() - 1);
    std::optional<Project> around = openGroup(project, outer);
    Clip* clip = around ? around->clip(path.back()) : nullptr;
    if (clip == nullptr || clip->as<GroupContent>() == nullptr) return;
    GroupContent& group = contentOf(*clip);
    const Micros before = timeline::durationOf(group.tracks), after = inside.duration();
    const bool wasWhole = group.start == 0 && clip->duration >= before;

    std::vector<Micros> markers;
    std::copy_if(around->markers.begin(), around->markers.end(), std::back_inserter(markers), [clip](Micros marker) { return !clip->covers(marker); });
    for (const Micros marker : inside.markers) {
        if (const Micros at = timeOutside(*clip, marker); at >= 0) markers.push_back(at);
    }
    std::sort(markers.begin(), markers.end());
    markers.erase(std::unique(markers.begin(), markers.end()), markers.end());

    group.tracks = std::move(inside.tracks);
    around->name = std::move(inside.name);
    around->canvas = inside.canvas;
    around->assets = std::move(inside.assets);
    around->linked = inside.linked;
    around->markers = std::move(markers);
    around->nextId = std::max(around->nextId, inside.nextId);
    if (after > 0 && after != before) {
        group.start = std::clamp<Micros>(group.start, 0, std::max<Micros>(after - timeline::kShortestClip, 0));
        const Micros most = after - group.start;
        if (wasWhole || clip->duration > most) setLength(*around, path.back(), most);
    }
    closeGroup(project, outer, std::move(*around));
}

void renumber(Project& project, Clip& clip) {
    auto* group = clip.as<GroupContent>();
    if (group == nullptr) return;
    for (Track& track : group->tracks) {
        track.id = project.newId<timeline::TrackId>();
        for (Clip& inside : track.clips) {
            inside.id = project.newId<ClipId>();
            renumber(project, inside);
        }
    }
}

}  // namespace kortavo::edit
