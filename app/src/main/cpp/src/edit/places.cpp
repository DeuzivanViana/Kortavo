#include "edit/places.h"

#include <algorithm>
#include <cstdio>
#include <tuple>

namespace kortavo::edit {
namespace {

using timeline::Asset;
using timeline::AssetKind;
using timeline::Clip;
using timeline::ClipId;
using timeline::MediaContent;
using timeline::Project;
using timeline::Track;
using timeline::TrackKind;

constexpr Micros kTouching = kSecond / 100;  // pieces this near go on where the other ends

// Every clip that may be exchanged, with the moment it is seen. `shift` leads from the time of the tracks to the movie's,
// where they are seen from `begin` to `end`.
template <typename Visit>
void forEachOpen(const std::vector<Track>& tracks, Micros shift, Micros begin, Micros end, const Visit& visit) {
    for (const Track& track : tracks) {
        if (track.locked || track.hidden) continue;
        for (const Clip& clip : track.clips) {
            const Micros from = std::max(clip.start + shift, begin), to = std::min(clip.end() + shift, end);
            if (clip.locked || from >= to) continue;
            visit(track, clip, from);
            if (const auto* group = clip.as<timeline::GroupContent>()) forEachOpen(group->tracks, clip.start + shift - group->start, from, to, visit);
        }
    }
}

template <typename Visit>
void forEachOpen(const Project& project, const Visit& visit) { forEachOpen(project.tracks, 0, 0, project.duration(), visit); }

template <typename Change>
void changeClips(Project& project, const std::vector<ClipId>& clips, const Change& change) {
    timeline::forEachClip(project.tracks, [&](Clip& clip) {
        if (std::find(clips.begin(), clips.end(), clip.id) != clips.end()) change(clip);
    });
}

struct Piece {
    ClipId clip;
    timeline::AssetId asset;
    Micros from, to, start;
    bool isPicture, isPhoto;
};

// The part of its curve that the clip plays. A cut leaves the points of what it took away.
timeline::SpeedCurve playedCurve(const Clip& clip, const MediaContent& media) {
    return timeline::between(media.curve, media.sourceStart, timeline::sourceTimeAt(media, clip.duration));
}

double slowestOf(const Clip& clip, const MediaContent& media) {
    if (media.curve.empty()) return media.speed;
    const timeline::SpeedCurve played = playedCurve(clip, media);
    return std::min_element(played.begin(), played.end(), [](const auto& a, const auto& b) { return a.speed < b.speed; })->speed;
}

std::string secondsText(Micros time) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f s", toSeconds(time));
    return text;
}

}  // namespace

std::vector<Place> placesOf(const Project& project) {
    std::vector<Piece> pieces;
    forEachOpen(project, [&](const Track& track, const Clip& clip, Micros start) {
        const auto* media = clip.as<MediaContent>();
        const Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
        if (asset == nullptr || (asset->kind != AssetKind::Video && asset->kind != AssetKind::Image)) return;
        pieces.push_back({clip.id, asset->id, media->sourceStart, timeline::sourceTimeAt(*media, clip.duration), start, track.kind != TrackKind::Audio, asset->kind == AssetKind::Image});
    });
    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return std::tie(a.asset, a.from, a.start, a.clip) < std::tie(b.asset, b.from, b.start, b.clip); });

    struct Found {
        Place place;
        bool isSeen = false;
    };
    std::vector<Found> all;
    for (const Piece& piece : pieces) {
        const bool goesOn = !all.empty() && all.back().place.asset == piece.asset && (piece.isPhoto || piece.from <= all.back().place.to + kTouching);
        if (!goesOn) all.push_back({{{}, piece.asset, piece.from, piece.to, piece.start}});
        Found& found = all.back();
        // What is only heard does not say when it is seen.
        found.place.start = piece.isPicture && found.isSeen ? std::min(found.place.start, piece.start) : piece.isPicture ? piece.start : found.place.start;
        found.isSeen |= piece.isPicture;
        found.place.to = std::max(found.place.to, piece.to);
        found.place.clips.push_back(piece.clip);
    }
    std::vector<Place> places;
    for (Found& found : all) {
        if (found.isSeen) places.push_back(std::move(found.place));
    }
    std::stable_sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.start < b.start; });
    return places;
}

std::vector<TextPlace> textPlacesOf(const Project& project) {
    std::vector<TextPlace> places;
    forEachOpen(project, [&](const Track& track, const Clip& clip, Micros start) {
        const auto* text = clip.as<timeline::TextContent>();
        if (text == nullptr || track.kind == TrackKind::Caption) return;
        const auto same = std::find_if(places.begin(), places.end(), [&](const TextPlace& place) { return place.text == text->text; });
        if (same == places.end()) return places.push_back({{clip.id}, text->text, start});
        same->clips.push_back(clip.id);
        same->start = std::min(same->start, start);
    });
    std::stable_sort(places.begin(), places.end(), [](const TextPlace& a, const TextPlace& b) { return a.start < b.start; });
    return places;
}

Status fillPlace(Project& project, const Place& place, timeline::AssetId with) {
    const Asset* next = project.asset(with);
    if (next == nullptr || (next->kind != AssetKind::Video && next->kind != AssetKind::Image)) return Status::failure("This file has no picture");
    const bool isVideo = next->kind == AssetKind::Video, hasAudio = next->hasAudio;
    const double slower = isVideo && place.length() > next->duration ? static_cast<double>(next->duration) / static_cast<double>(place.length()) : 1;
    bool isTooSlow = false;
    changeClips(project, place.clips, [&](const Clip& clip) {
        const auto* media = clip.as<MediaContent>();
        isTooSlow |= media != nullptr && !media->frozen && slower < 1 && slowestOf(clip, *media) * slower < timeline::kSlowest;
    });
    if (isTooSlow) return Status::failure("This video is too short: " + secondsText(place.length()) + " are needed");

    const auto fill = [&](Clip& clip) {
        auto* media = clip.as<MediaContent>();
        if (media == nullptr) return;
        // Slowed down, the points beyond what is played could get slower than any may be.
        if (slower < 1 && !media->curve.empty()) media->curve = playedCurve(clip, *media);
        media->asset = with;
        const auto placed = [&](Micros at) { return static_cast<Micros>(static_cast<double>(at - place.from) * slower); };
        // A photo keeps the numbers, for a video that may follow it.
        media->sourceStart = std::max<Micros>(placed(media->sourceStart), 0);
        media->speed *= slower;
        for (timeline::SpeedPoint& point : media->curve) point = {placed(point.at), point.speed * slower};
        media->curve = timeline::withRoom(std::move(media->curve));
        media->steady = 0;
        clip.sound.beats.clear();
    };
    const auto fillTracks = [&](const auto& self, std::vector<Track>& tracks) -> void {
        for (Track& track : tracks) {
            for (Clip& clip : track.clips) {
                if (auto* group = clip.as<timeline::GroupContent>()) self(self, group->tracks);
                if (std::find(place.clips.begin(), place.clips.end(), clip.id) == place.clips.end()) continue;
                // The voice of the old video has no business in the new movie.
                if (track.kind == TrackKind::Audio && !hasAudio) clip.sound.muted = true;
                else fill(clip);
            }
        }
    };
    fillTracks(fillTracks, project.tracks);
    return Status::success();
}

void writePlace(Project& project, const std::vector<ClipId>& clips, const std::string& text) {
    changeClips(project, clips, [&](Clip& clip) {
        auto* content = clip.as<timeline::TextContent>();
        if (content == nullptr) return;
        content->text = text;
        content->words.clear();  // their times belonged to the old ones
    });
}

bool hasCaptions(const Project& project) {
    return std::any_of(project.tracks.begin(), project.tracks.end(), [](const Track& track) { return track.kind == TrackKind::Caption && !track.clips.empty(); });
}

void removeCaptions(Project& project) {
    std::erase_if(project.tracks, [](const Track& track) { return track.kind == TrackKind::Caption; });
}

}  // namespace kortavo::edit
