#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "timeline/clip.h"
#include "timeline/motion_path.h"

namespace kortavo::timeline {

enum class AssetKind { Video, Image, Audio, Model, Lut };

// What was found out about who is seen in a stretch of a file: a file with a matte for each of its pictures.
struct Cutout {
    std::string path;
    Micros from = 0, to = 0;

    bool operator==(const Cutout&) const = default;
};

// A file the project uses. Clips point at it, so many can share one.
struct Asset {
    AssetId id = AssetId::None;
    AssetKind kind = AssetKind::Video;
    std::string path, name;
    Micros duration = 0;  // 0 for pictures
    int width = 0, height = 0;  // as it is seen, after its rotation
    bool hasAudio = false;
    // Of a copy that runs backwards: the file it was made of, and from where in it. See edit/reversal.h.
    AssetId reversedOf = AssetId::None;
    Micros reversedStart = 0;
    SharedPath motion{};  // once it was looked for, to take the trembling out
    std::vector<Target> targets{};  // what was followed in it, for layers to be pinned to
    std::vector<Cutout> cutouts{};  // the newest last

    bool operator==(const Asset&) const = default;
};

struct Canvas {
    int ratioWidth = 9, ratioHeight = 16;
    Color background{0, 0, 0};
    float blur = 0;  // over 0: what the picture leaves free shows the picture itself, blurred
    bool fill = false;  // main pictures cover the canvas, cut at their sides, instead of lying whole inside
    bool asFirst = false;  // the first video on the main track gives it its shape

    float aspect() const { return static_cast<float>(ratioWidth) / static_cast<float>(ratioHeight); }
    bool operator==(const Canvas&) const = default;
};

// Everything the user made. A plain value: an edit changes a copy, undo goes back to an old one, and the export keeps
// working on its own while the editing goes on.
struct Project {
    std::string name;
    Canvas canvas;
    std::vector<Asset> assets;
    std::vector<Track> tracks{Track{.id = TrackId{1}, .kind = TrackKind::Main}};  // the main one is always there
    bool linked = true;  // what lies over a main clip moves with it
    std::vector<Micros> markers{};  // moments the user marked, in order
    uint32_t nextId = 2;

    Micros duration() const;
    const Asset* asset(AssetId id) const;
    const Target* target(TargetId id) const;
    const Asset* assetOf(TargetId id) const;  // the file it is in

    Track& main() { return tracks.front(); }
    const Track& main() const { return tracks.front(); }

    // One on these tracks, not inside of a group.
    const Clip* clip(ClipId id) const;
    Clip* clip(ClipId id);
    const Track* trackOf(ClipId id) const;
    Track* trackOf(ClipId id);
    // By itself or with its track.
    bool isLocked(ClipId id) const;
    // Moves with the main clip it lies over. Sound only does when the user said so.
    bool follows(ClipId id) const;
    bool follows(const Clip& clip, TrackKind on) const;  // the same for one at hand, without looking for it
    // The first clip of a track there.
    const Clip* clipAt(const Track& track, Micros time) const { return timeline::clipAt(track, time); }

    template <typename Id>
    Id newId() { return static_cast<Id>(nextId++); }

    bool operator==(const Project&) const = default;
};

// The files that clips show or play, and those they were made of.
std::set<AssetId> usedAssets(const Project& project);
// Forgets all others. Only for when there is nothing to undo.
void removeUnusedAssets(Project& project);

// The first picture of the movie: of the main track, or of the layers over it when that has none. Nothing while no clip
// shows a video or a photo.
struct FirstPicture {
    const Asset* asset = nullptr;
    Micros time = 0;  // in the file
};
std::optional<FirstPicture> firstPicture(const Project& project);

// The longest a clip can be from where it begins in its file or its group; nothing for what has no end, such as pictures.
std::optional<Micros> longestFor(const Project& project, const Clip& clip);
bool makesSound(const Project& project, const Clip& clip);
// Whether there is any in it, though it may be muted itself.
bool hasSound(const Project& project, const Clip& clip);

// Whether clips of these tracks can go over into each other: those with a picture of their own. Captions change too often.
constexpr bool hasTransitions(TrackKind kind) { return kind == TrackKind::Main || kind == TrackKind::Overlay || kind == TrackKind::Text; }
// The clip that begins where this one, which is on the track, ends; null when there is a gap.
const Clip* nextTo(const Track& track, const Clip& clip);

// A cut shorter than this cannot be touched, and no frame rate shows it.
constexpr Micros kShortestClip = kSecond / 10;

}  // namespace kortavo::timeline
