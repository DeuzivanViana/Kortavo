#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "timeline/look.h"
#include "timeline/path.h"
#include "timeline/speed_curve.h"
#include "timeline/target.h"

namespace kortavo::timeline {

enum class ClipId : uint32_t { None = 0 };
enum class AssetId : uint32_t { None = 0 };
enum class TrackId : uint32_t { None = 0 };

// ---------------------------------------------------------------- what a clip shows or plays

struct Point {
    float x = 0, y = 0;

    bool operator==(const Point&) const = default;
};

// Part of an imported file.
struct MediaContent {
    AssetId asset = AssetId::None;
    Micros sourceStart = 0;  // where in the file the clip begins
    double speed = 1;
    bool keepPitch = true;
    bool frozen = false;  // shows the picture at sourceStart all the time
    float steady = 0;     // how much of the trembling is taken out, to 1; needs the motion of the asset
    SpeedCurve curve{};      // when it has points, they count and not `speed`
    bool smooth = false;     // where a video is slowed down, pictures are made up between those it has

    bool operator==(const MediaContent&) const = default;
};

enum class Align { Left, Center, Right };

struct TextStyle {
    std::string font = "sans";  // an id of render/catalog.h
    float size = 0.06f;         // of a line, as a part of the canvas height
    bool bold = true, italic = false, uppercase = false;
    Color color{255, 255, 255};
    float outline = 0;  // width as a part of the size
    Color outlineColor{0, 0, 0};
    float shadow = 0;  // distance as a part of the size
    Color shadowColor{0, 0, 0, 150};
    Color second{0, 0, 0, 0};  // of the lower edge of each line, with the color above it; transparent: only one color
    float glow = 0;            // how far around the letters, as a part of the size
    Color glowColor{255, 255, 255};
    Color box{0, 0, 0, 0};
    Color highlight{255, 210, 40};  // of the word being said, in captions
    // What lies under that word, where its way to show has something there.
    float markCorner = -1;             // from 0, square, to 1, round; below 0: as the way has it
    float markSize = 1, markLine = 1;  // times what the way has: the room around the word, and how thick a line is
    Align align = Align::Center;
    float lineSpacing = 1.15f;

    bool operator==(const TextStyle&) const = default;
};

// How captions show which word is being said. They need word times; without them the time is shared by length.
// render/spoken.cpp says what each is.
enum class Karaoke {
    None, Color, Box, OneByOne, Grow, Underline, Frame, Glow, Trail, Spotlight, Sweep, Swipe, Pill, Jump, Tilt, Turn, Stamp, Stretch, PillJump, BoxTilt,
    Slide, Impact, Glitch, Ripple, Typing, Flip, Heartbeat, RiseFall,
    Secret, Redacted, Circled, Squiggle, Slots, Magnet, Shine, Magnifier, Rubber
};

struct TimedWord {
    std::string text;
    Micros start = 0, end = 0;  // from the start of the clip

    bool operator==(const TimedWord&) const = default;
};

struct TextContent {
    std::string text;
    TextStyle style;
    Karaoke karaoke = Karaoke::None;
    std::vector<TimedWord> words;  // may be empty

    bool operator==(const TextContent&) const = default;
};

enum class Fill { None, Plain, Linear, Radial };

// A shape made of lines, sharp at any size, like in a drawing program: an outline from render/catalog.h, filled, drawn
// along its edge, or both. Nearly every number can move, so shapes can draw themselves, breathe, and turn into rows
// and circles of copies.
struct ShapeContent {
    std::string outline = "rectangle";
    // What the outline makes of them is in its entry: corners, points, how deep.
    std::array<Animated, 3> dials;
    std::vector<Point> drawn;  // of a drawing: from -1 to 1
    Path path;                 // of the outline "path", which the user forms point by point
    Animated width = 0.3f, height = 0.3f;  // in canvas heights
    Animated corner = 0;                   // how round corners are

    Fill fill = Fill::Plain;
    Color color{255, 255, 255}, second{120, 120, 120};
    Animated gradient = 0;  // the direction, in degrees

    Animated stroke = 0;  // width of the line, as a part of the smaller side
    Color strokeColor{255, 255, 255};
    Animated trimFrom = 0, trimTo = 1, trimShift = 0;  // the part of the line that is seen
    Animated dash = 0;                                  // length of a dash, as a part of the smaller side; 0: no dashes

    Animated glow = 0;

    Animated copies = 1;
    Animated stepX = 0, stepY = 0, stepTurn = 0, stepScale = 1, stepOpacity = 1;  // from each copy to the next
    Animated around = 0;  // over 0: the copies stand on a circle this large instead

    bool operator==(const ShapeContent&) const = default;
};

// A picture made by a formula of render/patterns.cpp from three colors, which may be bent on its way to the screen: a plain
// card, a gradient, a grid that waves.
struct BackdropContent {
    std::string pattern;
    Color first, second, third{255, 255, 255};  // the ground, what is drawn on it, and what stands out
    std::array<Animated, 3> dials{};            // what they are is in the entry of the pattern
    Animated zoom = 1, turn = 0;
    Animated line = 0.003f, glow = 0;  // of patterns that have lines: how thick, in canvas heights
    std::string warp;                  // what bends it, an entry of render/warps.cpp; empty: nothing
    Animated bend = 0.5f, bendSize = 1;
    float speed = 1;   // 0: it stands still
    Micros start = 0;  // the moment of its movement the clip begins with

    bool operator==(const BackdropContent&) const = default;
};
constexpr float kFastestBackdrop = 4;

// Changes everything drawn below it while it lasts, with the effect, filter and adjustments of its Look.
struct EffectContent {
    bool operator==(const EffectContent&) const = default;
};

// A body in space: a form made by the program, or an imported file. Its Transform turns it.
struct ModelContent {
    std::string form = "cube";        // an id of model/forms.h; empty: the file
    AssetId asset = AssetId::None;    // the file
    AssetId picture = AssetId::None;  // a photo or a video on its faces
    Color color{255, 255, 255};       // what light it throws back; of the colors of a file, only that part
    Animated width = 1, height = 1, depth = 1;  // stretch it
    Animated shine = 0.4f;

    bool operator==(const ModelContent&) const = default;
};

// Everything is seen through it while it lasts. At first it stands so that clips look as they do without one. It hangs
// on an arm: the arm goes from a place in the scene to the camera, and the camera can look elsewhere from its end.
struct CameraContent {
    Animated x = 0, y = 0, depth = 0;  // of the place the arm holds on to, in canvas heights
    Animated z = 0;                    // how much shorter the arm is
    Animated orbitX = 0, orbitY = 0;   // degrees, of the arm around that place
    Animated lookX = 0, lookY = 0;     // degrees up and to the right, of the camera at the end of the arm
    Animated roll = 0;
    Animated lens = 1;      // over 1: nearer without going there
    Animated focus = 1.5f, soften = 0;  // the distance that is sharp, and how soft the rest gets
    Animated fog = 0;
    Color fogColor{200, 208, 220};
    Animated lightTurn = -35, lightHeight = 40;  // degrees: from the left or the right, and from above
    Animated ambience = 0.35f;                   // the light that is everywhere

    bool operator==(const CameraContent&) const = default;
};

struct Track;

// Layers that act as one: a timeline of its own inside of a clip, drawn alone on an empty canvas. What is done to the
// clip is done to the picture and the sound of all of them together.
struct GroupContent {
    std::string name;
    std::vector<Track> tracks;  // as those of a project, the main one first; times count from the start of the group
    Micros start = 0;           // where in there the clip begins

    bool operator==(const GroupContent& other) const;
};

using Content = std::variant<MediaContent, TextContent, ShapeContent, BackdropContent, EffectContent, ModelContent, CameraContent, GroupContent>;

// ---------------------------------------------------------------- the clip

// What makes a voice easier to understand. Nothing of it changes the file.
struct VoiceCare {
    static constexpr float kMostDecibels = 12;

    float noise = 0;                        // how much of what never stops is taken out, 0 to 1
    float bass = 0, middle = 0, treble = 0;  // decibels
    float even = 0;                         // how much closer loud and quiet get, 0 to 1

    bool isOn() const { return *this != VoiceCare{}; }
    bool operator==(const VoiceCare&) const = default;
};

struct Sound {
    Animated volume = 1;  // 0 to 2
    Micros fadeIn = 0, fadeOut = 0;
    bool muted = false;
    float duck = 0;  // how much quieter it gets while the clips that have none of this speak, 0 to 1
    VoiceCare care;  // of a group: nothing
    std::vector<Micros> beats;  // from the start of the file, for clips to snap to

    bool operator==(const Sound&) const = default;
};

// Whether a clip that lies over a main clip moves with it: as the whole project does, or as the user said for this one.
enum class Follow { AsProject, Always, Never };

constexpr Micros kUsualTransition = kSecond;

struct Clip {
    ClipId id = ClipId::None;
    Micros start = 0, duration = 0;
    Content content;
    Look look;
    Sound sound;
    // Into the clip that follows, on the main track. Lies around the cut, half on each side.
    Styled transition;
    Micros transitionTime = kUsualTransition;
    bool locked = false;  // no finger moves, cuts short or deletes it
    Follow follow = Follow::AsProject;
    Pin pin;  // to something that moves in a video

    Micros end() const { return start + duration; }
    bool covers(Micros time) const { return time >= start && time < end(); }

    template <typename Kind>
    const Kind* as() const { return std::get_if<Kind>(&content); }
    template <typename Kind>
    Kind* as() { return std::get_if<Kind>(&content); }

    bool operator==(const Clip&) const = default;
};

// ---------------------------------------------------------------- the track

// In drawing order: each kind lies over the ones before it.
enum class TrackKind { Main, Overlay, Effect, Text, Caption, Audio };

struct Track {
    TrackId id = TrackId::None;
    TrackKind kind = TrackKind::Main;
    std::vector<Clip> clips{};  // by start, never over each other
    bool hidden = false, muted = false;
    bool locked = false;  // and with it all of its clips
    std::string language{};  // of captions, as in captions/languages.h; empty: nobody said

    bool operator==(const Track&) const = default;
};

inline bool GroupContent::operator==(const GroupContent& other) const { return name == other.name && start == other.start && tracks == other.tracks; }

// When the last clip ends.
Micros durationOf(const std::vector<Track>& tracks);
// The first clip of a track there.
const Clip* clipAt(const Track& track, Micros time);
// Groups in groups go no deeper.
constexpr int kDeepestGroup = 6;

// Every clip, and those inside of groups after their group.
template <typename Tracks, typename Visit>
void forEachClip(Tracks& tracks, const Visit& visit) {
    for (auto& track : tracks) {
        for (auto& clip : track.clips) {
            visit(clip);
            if (auto* group = clip.template as<GroupContent>()) forEachClip(group->tracks, visit);
        }
    }
}

// The time in the file for a time from the start of the clip, which may lie outside of it in a transition.
Micros sourceTimeAt(const MediaContent& media, Micros local);
// The same without rounding, for who adds up many small steps.
double sourcePlaceAt(const MediaContent& media, double local);
// How long `duration` of the clip is in the file.
Micros sourceLength(const MediaContent& media, Micros duration);
// The time from the start of the clip at which it is at this place in the file. Not for one that is frozen.
double localTimeOf(const MediaContent& media, double source);
double speedAt(const MediaContent& media, Micros local);

}  // namespace kortavo::timeline
