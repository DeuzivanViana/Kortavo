// How a clip looks: everything the panels change about the picture. Plain values, so a clip can be copied, compared,
// saved and undone without special care.
#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "base/color.h"
#include "timeline/animated.h"
#include "timeline/grading.h"
#include "timeline/path.h"
#include "timeline/timing.h"

namespace kortavo::timeline {

// Where the picture is. 1 is the height of the canvas for lengths, so a project keeps its look when its shape changes.
struct Transform {
    Animated x = 0, y = 0;  // of the middle, from the middle of the canvas
    Animated scale = 1;
    Animated stretchX = 1, stretchY = 1;  // its width and its height, on top of the scale
    Animated slantX = 0, slantY = 0;      // degrees; slant.h says what they do
    Animated rotation = 0;  // degrees, clockwise
    Animated opacity = 1;
    Animated tiltX = 0, tiltY = 0;  // degrees into the depth, around the lying and the standing axis
    Animated z = 0;                 // away from who looks
    Animated blur = 0;
    bool onScreen = false;          // stays there when a camera moves
    bool flipX = false, flipY = false;

    bool operator==(const Transform&) const = default;
};

// What is cut off each side, as a part of the picture.
struct Crop {
    static constexpr float kMost = 0.95f;  // of both sides together: something must stay

    float left = 0, top = 0, right = 0, bottom = 0;

    bool operator==(const Crop&) const = default;
};

// Some groups of numbers exist twice: with `Animated` in a clip, and with `float` for one moment of it, which is what
// gets drawn. at() goes from one to the other.

// Every one from -1 to 1 (0 changes nothing), but vignette, grain and sharpness, which go from 0.
template <typename Number>
struct AdjustmentsOf {
    Number exposure = 0, contrast = 0, saturation = 0, temperature = 0, tint = 0;
    Number highlights = 0, shadows = 0, fade = 0, vignette = 0, sharpness = 0, grain = 0;

    bool operator==(const AdjustmentsOf&) const = default;
};
using Adjustments = AdjustmentsOf<float>;

inline Adjustments at(const AdjustmentsOf<Animated>& a, Micros time) {
    return {a.exposure.at(time), a.contrast.at(time), a.saturation.at(time), a.temperature.at(time), a.tint.at(time), a.highlights.at(time),
            a.shadows.at(time), a.fade.at(time), a.vignette.at(time), a.sharpness.at(time), a.grain.at(time)};
}

// An entry of one of the lists in render/catalog.h, and how strong it is.
template <typename Number>
struct StyledOf {
    std::string id;  // empty: none
    Number amount = 1;

    bool operator==(const StyledOf&) const = default;
};
using Styled = StyledOf<float>;

inline Styled at(const StyledOf<Animated>& styled, Micros time) { return {styled.id, styled.amount.at(time)}; }

// One of the effects lying one over the other: an entry of the same lists with everything that can be set about it.
constexpr float kNotSet = -1000;
struct EffectUse {
    std::string id;
    bool on = true;
    Animated amount = 0.7f;
    std::array<Animated, 3> dials{kNotSet, kNotSet, kNotSet};  // what they are is in its entry
    Color color{255, 255, 255};
    Micros from = 0, to = 0;  // the stretch of the clip that has it; with `to` 0, until the end
    Timing timing{};          // whether it comes and goes with a rhythm

    bool covers(Micros local) const { return local >= from && (to == 0 || local < to); }
    bool operator==(const EffectUse&) const = default;
};
constexpr size_t kMostEffects = 8;

enum class MaskShape { None, Linear, Mirror, Circle, Rectangle, Heart, Star, Free };

template <typename Number>
struct MaskOf {
    MaskShape shape = MaskShape::None;
    Number x = 0, y = 0;  // of the middle, in halves of the picture
    Number size = 0.6f, rotation = 0, feather = 0.02f;
    bool inverted = false;
    // Of the shape Free, only in a clip: its contours, where 1 is `size` halves of the height of the picture. Where an odd
    // number of them lies around a place, it is seen.
    Path path;

    bool operator==(const MaskOf&) const = default;
};
using Mask = MaskOf<float>;

inline Mask at(const MaskOf<Animated>& m, Micros time) {
    return {m.shape, m.x.at(time), m.y.at(time), m.size.at(time), m.rotation.at(time), m.feather.at(time), m.inverted, {}};
}

// How a pixel is compared with the color that goes. Screen: how much of it is in the pixel, light or dark, which keeps hair
// and shadows soft. Exact: how far the pixel is from it, for any color.
enum class KeyMethod { Screen, Exact };

constexpr size_t kMostKeyColors = 4;

// Makes colors see-through: a green screen. In three steps: which pixels go, what is made of that matte, and the light of
// the wall that is taken off what stays. edit/keying.h changes the colors.
template <typename Number>
struct ChromaKeyOf {
    bool on = false;
    KeyMethod method = KeyMethod::Screen;
    Color color{70, 170, 85};  // as a lit wall comes out of a camera, paler than its paint
    std::vector<Color> more;  // others that go too, such as the same wall in the shade
    Number reach = 0.45f, softness = 0.3f;
    Number light = 0;             // how much brightness counts when colors are compared exactly
    Number black = 0, white = 1;  // what of the matte becomes all see-through, and all solid
    Number shrink = 0, feather = 0;
    Number spill = 1, keep = 0.5f;  // keep: how far other hues are left alone

    bool operator==(const ChromaKeyOf&) const = default;
};
using ChromaKey = ChromaKeyOf<float>;

inline ChromaKey at(const ChromaKeyOf<Animated>& k, Micros time) {
    return {k.on, k.method, k.color, k.more, k.reach.at(time), k.softness.at(time), k.light.at(time), k.black.at(time), k.white.at(time),
            k.shrink.at(time), k.feather.at(time), k.spill.at(time), k.keep.at(time)};
}

// Takes away what is behind the people in a video or a photo, with the matte that was made of it: see Asset::cutouts.
template <typename Number>
struct CutOutOf {
    bool on = false;
    bool inverted = false;  // the people go, and what is behind them stays
    Number shrink = 0, feather = 0;

    bool operator==(const CutOutOf&) const = default;
};
using CutOut = CutOutOf<float>;

inline CutOut at(const CutOutOf<Animated>& c, Micros time) { return {c.on, c.inverted, c.shrink.at(time), c.feather.at(time)}; }

// What lies between the front and the back of a flat layer that was made thick: what its edge shows, one color, from the one
// to the other, thin sheets one behind the other, or lines that shine.
enum class SolidSide { Edge, Plain, Fade, Sheets, Neon };
// What is seen from behind: the picture as through glass, the right way round, one color, or nothing.
enum class SolidBack { Mirrored, Readable, Plain, Empty };

// Makes a body out of a flat layer: its own outline, pulled into the depth. The back counts without thickness too.
template <typename Number>
struct SolidOf {
    Number depth = 0;    // canvas heights, at scale 1
    Number taper = 0;    // how much larger the far end is; -1: a point
    Number shade = 0.6f;  // how much darker the sides get that turn away from the light
    SolidSide side = SolidSide::Edge;
    SolidBack back = SolidBack::Mirrored;
    Color sideColor{255, 196, 52}, backColor{28, 28, 32};

    bool operator==(const SolidOf&) const = default;
};
using Solid = SolidOf<float>;
inline bool isFlat(const Solid& s) { return s.depth <= 0 && s.back == SolidBack::Mirrored; }

inline Solid at(const SolidOf<Animated>& s, Micros time) { return {s.depth.at(time), s.taper.at(time), s.shade.at(time), s.side, s.back, s.sideColor, s.backColor}; }

enum class Blend { Normal, Screen, Multiply, Add, Darken, Lighten };

// How a clip comes, goes, and moves in between.
struct Motion {
    std::string in, out, loop;  // ids of render/catalog.h
    Micros inTime = kSecond / 2, outTime = kSecond / 2;
    // How much of the way of everything that moves the clip is smeared, as by the open shutter of a camera, from 0 to 1.
    float blur = 0;

    bool operator==(const Motion&) const = default;
};

struct Look {
    Transform transform;
    Crop crop;
    AdjustmentsOf<Animated> adjust;
    GradingOf<Animated> grading;
    StyledOf<Animated> filter;
    std::vector<EffectUse> effects;  // the first one works on the picture, each other on what the one before made
    MaskOf<Animated> mask;
    ChromaKeyOf<Animated> chroma;
    CutOutOf<Animated> cutOut;
    SolidOf<Animated> solid;
    Blend blend = Blend::Normal;
    Motion motion;

    bool operator==(const Look&) const = default;
};

}  // namespace kortavo::timeline
