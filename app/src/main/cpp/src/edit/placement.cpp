#include "edit/placement.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace kortavo::edit {
namespace {

using timeline::AssetKind;

// Something that lies over a main clip, and how far from its start.
struct Anchor {
    ClipId clip, main;
    Micros offset;
};

std::vector<Anchor> anchorsOf(const Project& project) {
    std::vector<Anchor> anchors;
    for (const Track& track : project.tracks) {
        for (const Clip& clip : track.clips) {
            if (!project.follows(clip, track.kind)) continue;
            if (const Clip* under = timeline::clipAt(project.main(), clip.start)) anchors.push_back({clip.id, under->id, clip.start - under->start});
        }
    }
    return anchors;
}

void closeGaps(Track& main) {
    Micros at = 0;
    for (Clip& clip : main.clips) {
        clip.start = at;
        at = clip.end();
    }
}

// In one go over each track: one clip at a time, every one would move all those behind it, which a long movie makes felt.
void follow(Project& project, const std::vector<Anchor>& anchors) {
    std::unordered_map<ClipId, const Clip*> mains;
    for (const Clip& main : project.main().clips) mains.emplace(main.id, &main);
    std::unordered_map<ClipId, Micros> starts;
    for (const Anchor& anchor : anchors) {
        // Over a part that was trimmed away, it stays at the edge that is left.
        if (const auto main = mains.find(anchor.main); main != mains.end()) starts.emplace(anchor.clip, main->second->start + std::clamp<Micros>(anchor.offset, 0, main->second->duration));
    }
    struct Moved {
        Clip clip;
        timeline::TrackId track;
        TrackKind kind;
    };
    std::vector<Moved> moved;
    for (Track& track : project.tracks) {
        const auto stays = [&starts](const Clip& clip) {
            const auto start = starts.find(clip.id);
            return start == starts.end() || start->second == clip.start;
        };
        const auto going = std::stable_partition(track.clips.begin(), track.clips.end(), stays);
        for (auto clip = going; clip != track.clips.end(); ++clip) {
            clip->start = starts.at(clip->id);
            moved.push_back({std::move(*clip), track.id, track.kind});
        }
        track.clips.erase(going, track.clips.end());
    }
    // All are off their tracks before the first is placed, so they do not block each other.
    for (Moved& each : moved) place(project, std::move(each.clip), each.kind, each.track);
    removeEmptyTracks(project);
}

}  // namespace

TrackKind naturalTrack(const Project& project, const Clip& clip) {
    if (clip.as<timeline::TextContent>() != nullptr) return TrackKind::Text;
    if (clip.as<timeline::EffectContent>() != nullptr || clip.as<timeline::CameraContent>() != nullptr) return TrackKind::Effect;
    if (const auto* group = clip.as<timeline::GroupContent>()) {
        // Where the highest of what is in it would be.
        TrackKind most = TrackKind::Audio;
        for (const Track& track : group->tracks) {
            if (track.clips.empty() || track.kind == TrackKind::Audio) continue;
            if (track.kind == TrackKind::Text || track.kind == TrackKind::Caption) return TrackKind::Text;
            most = TrackKind::Overlay;
        }
        return most;
    }
    if (const auto* media = clip.as<timeline::MediaContent>()) {
        const timeline::Asset* asset = project.asset(media->asset);
        if (asset != nullptr && asset->kind == AssetKind::Audio) return TrackKind::Audio;
    }
    return TrackKind::Overlay;
}

bool hasRoom(const Track& track, Micros start, Micros end, ClipId except) {
    // They lie in order and never over each other.
    const auto first = std::partition_point(track.clips.begin(), track.clips.end(), [start](const Clip& clip) { return clip.end() <= start; });
    const auto other = std::find_if(first, track.clips.end(), [except](const Clip& clip) { return clip.id != except; });
    return other == track.clips.end() || other->start >= end;
}

void place(Project& project, Clip clip, TrackKind kind, timeline::TrackId preferred) {
    const auto fits = [&](const Track& track) { return track.kind == kind && hasRoom(track, clip.start, clip.end()); };
    auto& tracks = project.tracks;
    auto track = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id == preferred && fits(t); });
    if (track == tracks.end()) track = std::find_if(tracks.begin(), tracks.end(), fits);
    if (track == tracks.end()) {
        const auto after = std::find_if(tracks.begin(), tracks.end(), [kind](const Track& t) { return t.kind > kind; });
        track = tracks.insert(after, Track{.id = project.newId<timeline::TrackId>(), .kind = kind});
    }
    const auto before = std::partition_point(track->clips.begin(), track->clips.end(), [&](const Clip& c) { return c.start <= clip.start; });
    track->clips.insert(before, std::move(clip));
}

Clip take(Project& project, ClipId id) {
    std::vector<Clip>& clips = project.trackOf(id)->clips;
    const auto found = std::find_if(clips.begin(), clips.end(), [id](const Clip& clip) { return clip.id == id; });
    Clip clip = std::move(*found);
    clips.erase(found);
    return clip;
}

void removeEmptyTracks(Project& project) {
    std::erase_if(project.tracks, [](const Track& track) { return track.clips.empty() && track.kind != TrackKind::Main; });
}

std::vector<Clip>::iterator nearestCut(Track& main, Micros at) {
    return std::find_if(main.clips.begin(), main.clips.end(), [at](const Clip& clip) { return at < clip.start + clip.duration / 2; });
}

void changeMain(Project& project, const std::function<void(Track& main)>& change) {
    const std::vector<Anchor> anchors = anchorsOf(project);
    change(project.main());
    closeGaps(project.main());
    follow(project, anchors);
}

}  // namespace kortavo::edit
