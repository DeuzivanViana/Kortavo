// Everything the user can choose from by name. The panels list these tables and the compositor compiles them, so a new
// effect, transition, filter or movement is one entry here and nothing else.
#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::render {

// ---------------------------------------------------------------- effects and transitions: GLSL ES 3.00

// A number that forms a shape or an effect, such as how many points a star has. Without a label: not used.
enum class DialKind { Part, Count, Angle, Number, Seconds };
struct Dial {
    std::string_view label;
    float from = 0, to = 1, start = 0;
    DialKind kind = DialKind::Part;
};

enum class EffectGroup { Beat, Aura, Glitch, Light, Edge, Blur, Warp, Pattern, Depth, Move, Repeat, Key, Opacity };

// `code` defines `vec4 effect(vec2 uv)`. uv goes from 0 to 1, y down. Colors are multiplied by their alpha. It has:
//   `vec4 at(vec2 uv)`, the picture, and `vec4 seen(vec2 uv)`, which is empty beyond its edges
//   `amount`, 0 to 1; `dial1` to `dial3`, as `dials` says; `ink`, a color of the user's
//   `time` and `left`: seconds since the effect began and until it ends
//   `middle` and `extent`: where the clip is and half its size, in uv; `size` in pixels; `aspect`
//   `since`, seconds since the last hit of its rhythm, below 0 without one, and `count`, which hit that was; `amount` is less by then
//   `kept(rgb, alpha)`; `apart(uv, shift)`, red and blue beside it; `lightAround(uv, reach, least)` of what is bright, and
//   `lighter(rgb, light)` with it; `bodyAround(uv, reach)`, how much of the picture is near
//   `noise(vec2)` and `cloud(vec2)`, 0 to 1; `lumaOf(vec3)`; `towards(degrees)`, one canvas height that way, in uv
//   `turned(uv, radians)` around the middle; `turnedAround(uv, radians, point)`; `inSpace(uv, back, aside)`, at() of the
//   picture leaning into the depth
struct EffectEntry {
    std::string_view id, label;
    EffectGroup group;
    std::array<Dial, 3> dials;
    std::optional<Color> ink;  // what it is at first; none: it has no use for one
    std::string_view code;
    timeline::Rhythm rhythm = timeline::Rhythm::Always;  // what it follows at first
};
std::span<const EffectEntry> effects();
const EffectEntry* findEffect(std::string_view id);
std::span<const std::string_view> effectGroups();  // their names
timeline::EffectUse makeEffect(std::string_view id);
// Gives dials that are timeline::kNotSet the start of their entry.
void setStarts(timeline::EffectUse& use);

enum class TransitionGroup { Fade, Light, Move, Zoom, Wipe, Shape, Glitch, Warp, Texture, Depth };

// `code` defines `vec4 transition(vec2 uv)`: all of the first picture at 0, all of the second at 1. It has:
//   `vec4 from(vec2 uv)` and `vec4 to(vec2 uv)`, the two pictures, and `both(uv, part)`, a mix of them
//   `progress`, 0 to 1; `eased(progress)`, slow at both ends; `swell()`, from 0 to 1 in the middle and back
//   `spot(uv)`: in canvas heights from the middle, and `back(spot)`; `folded(uv)`: mirrored beyond the edges
//   `turned(uv, radians, zoom)` around the middle; `card(uv, radians, aside, away)`: where uv is on a picture that stands
//   in space, and how light it is there, below 0 beside it
//   `size`, `aspect`, `noise`, `cloud` and `lumaOf` as above
struct TransitionEntry {
    std::string_view id, label;
    TransitionGroup group;
    std::string_view code;
};
std::span<const TransitionEntry> transitions();
const TransitionEntry* findTransition(std::string_view id);
std::span<const std::string_view> transitionGroups();  // their names

// ---------------------------------------------------------------- filters: numbers for one color formula

struct Rgb {
    float r, g, b;
};

// What a colorist and a film do to a picture, in this order. What is not said changes nothing.
struct Grade {
    // color' = (color * gain + lift) ^ (1 / gamma), then contrast around the middle, then saturation.
    Rgb lift{0, 0, 0}, gamma{1, 1, 1}, gain{1, 1, 1};
    float contrast = 1, saturation = 1;

    // Before all of that: light that spreads around what is bright, and what the new red, green and blue are made of.
    Rgb halo{0, 0, 0};
    Rgb red{1, 0, 0}, green{0, 1, 0}, blue{0, 0, 1};
    // Between contrast and saturation, 0 to 1: the curve of a film, which goes softly into black and into white.
    float curve = 0;
    // After saturation. `vibrance` is more color where there is little; `density` makes strong colors darker, as dyes do.
    float vibrance = 0, density = 0;
    // Tints that leave black, white and the brightness as they are. `skin`, 0 to 1: how much of the first one skin is spared.
    Rgb shadows{0, 0, 0}, highlights{0, 0, 0};
    float skin = 0;
    float grain = 0;  // as in timeline::Adjustments, but less of it in black and in white
};
enum class FilterGroup { Cinema, Film, Drama, Night, Portrait, Nature, Vintage, Mono };
struct FilterEntry {
    std::string_view id, label;
    FilterGroup group;
    Grade grade;
};
std::span<const FilterEntry> filters();
std::span<const std::string_view> filterGroups();  // their names
const FilterEntry* findFilter(std::string_view id);

// ---------------------------------------------------------------- movements

// What a movement does to a clip in one moment.
struct Pose {
    float x = 0, y = 0;  // in canvas heights
    float scale = 1, rotation = 0, opacity = 1;
    float blur = 0;      // 0 to 1
    float shown = 1;     // the part that is seen, from the left
    float letters = 1;   // the part of a text that is written already
    float tiltX = 0, tiltY = 0;  // degrees into the depth
    float scrambled = 0;         // the part of a text that is other letters still

    // Only for words and letters. The first two slide the piece behind the edges of its own place, in parts of its size.
    float slipX = 0, slipY = 0;
    float stretchX = 1, stretchY = 1;
    float lean = 0;      // sideways, in heights
    float flash = 0;     // towards the highlight of the text
    float split = 0;     // of the colors, in heights of the text
    float blocks = 0;    // 0 to 1: made of ever larger squares
    float dissolved = 0;  // the part of the grains that is gone

    bool operator==(const Pose&) const = default;
};

// A letter that moves while its word does.
Pose together(const Pose& word, const Pose& letter);

// What a movement moves: the clip, or the words or letters of a text one after another. For those, x and y are in
// heights of the text instead.
enum class Unit { Whole, Words, Letters };

// Which of the words or letters is meant, among how many.
struct Place {
    int number = 0, of = 1;

    bool isOdd() const { return number % 2 == 1; }
    // From -1, the first, to 1, the last.
    float side() const { return of <= 1 ? 0.0f : 2 * static_cast<float>(number) / static_cast<float>(of - 1) - 1; }
    // Without a pattern, from 0 to 1, and always the same for the same place.
    float chance(int salt = 0) const;
};

// Who goes first.
enum class Order { Forward, Backward, FromMiddle, FromEnds, Mixed, Together };
// From 0, the first to move, to 1, the last.
float turnOf(Order order, const Place& place);

// Coming and going: `away` is 1 when it is not there yet and 0 when it has arrived.
struct EntranceEntry {
    std::string_view id, label;
    void (*pose)(float away, const Place& place, Pose& pose);
    Unit unit = Unit::Whole;
    bool textOnly = false;
    Order order = Order::Forward;
};
std::span<const EntranceEntry> entrances();
const EntranceEntry* findEntrance(std::string_view id);

// Going on all the time.
struct LoopEntry {
    std::string_view id, label;
    void (*pose)(float seconds, int number, Pose& pose);
    Unit unit = Unit::Whole;
};
std::span<const LoopEntry> loops();
const LoopEntry* findLoop(std::string_view id);

// ---------------------------------------------------------------- shapes: outlines.cpp and shape_presets.cpp

// A point of an outline, from -1 to 1, y down. Corners can be rounded by the user; the points of a curve cannot.
struct OutlinePoint {
    float x, y;
    bool isCorner = false;
    bool isNode = false;  // a corner is one too
};
inline constexpr int kRoundOfOutlines = 72;  // enough to be seen as round
struct OutlineEntry {
    std::string_view id, label;
    std::array<Dial, 3> dials;
    bool isClosed;
    // Null: the user made it. `round`: about how many points a whole circle of it gets. Those that are nodes are where
    // somebody drawing it by hand would put them: at its tips and where it turns, the same on both sides.
    void (*draw)(const std::array<float, 3>& dials, int round, std::vector<OutlinePoint>& points);
};
std::span<const OutlineEntry> outlines();
const OutlineEntry* findOutline(std::string_view id);

// A shape ready to use: an outline with its numbers set, maybe moving already.
struct ShapeEntry {
    std::string_view id, label;
    void (*make)(timeline::ShapeContent& shape);
};
std::span<const ShapeEntry> shapes();
timeline::ShapeContent makeShape(std::string_view id, Color color);

// ---------------------------------------------------------------- looks of texts and captions: text_presets.cpp

// Style, movement, and how the word being said is shown, all at once.
struct TextPresetEntry {
    std::string_view id, label;
    void (*apply)(timeline::TextContent& text, timeline::Motion& motion);
};
std::span<const TextPresetEntry> textPresets();
const TextPresetEntry* findTextPreset(std::string_view id);
bool isSpokenLook(const TextPresetEntry& entry);  // one that is about the word being said

// Where the movie is in a word of a text.
struct Saying {
    float swell = 0;  // from 0 to 1 and back while the word is said
    float room = 0;   // how much larger it may get
    float since = 0;  // seconds since it began, below 0 before
    float over = 0;   // seconds since it ended, below 0 before
};
// What the user can change of what lies under the word, which text_artist.cpp draws.
struct SpokenMark {
    float corner = -1;  // about how round it is at first, from 0 to 1; below 0: it has no corners
    bool hasRoom = false, hasLine = false;
};
// How the word being said stands out: spoken.cpp. text_artist.cpp draws what is not a movement.
struct SpokenEntry {
    std::string_view id, label;
    timeline::Karaoke karaoke;
    void (*pose)(const Saying& now, const Place& place, Pose& pose);  // of a word; null: it stays in its place
    SpokenMark mark{};
    void (*letter)(const Saying& now, const Place& inWord, Pose& pose) = nullptr;
};
std::span<const SpokenEntry> spokenWays();
const SpokenEntry* findSpokenWay(std::string_view id);
const SpokenEntry& spokenWay(timeline::Karaoke karaoke);

// ---------------------------------------------------------------- backdrops: GLSL ES 3.00 too

enum class PatternGroup { Lines, Shapes, Colors, Light };
std::span<const std::string_view> patternGroups();  // their names

// `code` defines `vec3 pattern(vec2 uv)`; uv goes from 0 to 1 where nothing bends it, and beyond where something does. It
// has the colors `first`, `second` and `third`, `dial1` to `dial3`, `time`, `aspect`, `noise`, and what
// gl/pattern_shader.cpp gives: lines that are as thick and as soft everywhere, however the pattern is bent.
struct PatternEntry {
    std::string_view id, label;
    PatternGroup group;
    std::array<Dial, 3> dials;
    bool hasLines, glows;
    std::string_view code;
};
std::span<const PatternEntry> patterns();
const PatternEntry* findPattern(std::string_view id);

// What bends a pattern. `code` defines `vec2 warp(vec2 p)`: how far the place p is pushed at full strength, both in canvas
// heights from the middle, from `time` and the same tools.
struct WarpEntry {
    std::string_view id, label, code;
};
std::span<const WarpEntry> warps();
const WarpEntry* findWarp(std::string_view id);

// Three colors that go together.
struct PaletteEntry {
    std::string_view id, label;
    Color first, second, third;
};
std::span<const PaletteEntry> palettes();

// A backdrop ready to use: backdrop_presets.cpp.
struct BackdropPreset {
    std::string_view id, label;
    std::string_view pattern, palette, warp;
    float bend = 0.5f, bendSize = 1, speed = 1;
    std::array<float, 3> dials{timeline::kNotSet, timeline::kNotSet, timeline::kNotSet};  // not set: as the pattern begins
    float line = 0.003f, glow = 0, zoom = 1, turn = 0;
};
std::span<const BackdropPreset> backdropPresets();
timeline::BackdropContent makeBackdrop(const BackdropPreset& preset);
// Of a pattern alone, with nothing that bends it.
timeline::BackdropContent makeBackdrop(std::string_view pattern);
// Another pattern with everything else as it is.
void setPattern(timeline::BackdropContent& backdrop, std::string_view pattern);
void setPalette(timeline::BackdropContent& backdrop, const PaletteEntry& palette);
// Any of the countless others; the same number gives the same one.
timeline::BackdropContent surprise(uint32_t number);

// ---------------------------------------------------------------- names only; who draws them knows the rest

struct NamedEntry {
    std::string_view id, label;
};
std::span<const NamedEntry> fonts();  // platform/font_book.cpp and own_fonts.cpp have their files

}  // namespace kortavo::render
