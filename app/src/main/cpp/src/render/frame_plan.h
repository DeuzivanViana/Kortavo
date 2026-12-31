// What one frame of the movie is made of, worked out without drawing anything: which layers, where, from which moment
// of which file, and in which order. The compositor only carries it out.
#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "render/catalog.h"
#include "render/pinning.h"
#include "render/shape_source.h"
#include "render/space.h"
#include "render/steady.h"
#include "timeline/project.h"
#include "timeline/slant.h"

namespace kortavo::render {

// ---------------------------------------------------------------- where the picture of a layer comes from
struct MediaSource {
    timeline::AssetId asset = timeline::AssetId::None;
    Micros time = 0;
    bool between = false;  // made up from the two pictures around that time, where the file has none

    bool operator==(const MediaSource&) const = default;
};

constexpr float kTextRoom = 0.9f;  // of the canvas width, where lines of a text break

struct TextSource {
    enum class Part { All, Letters, Box };  // Letters and Box: without the other, when only the letters move

    std::string text;
    timeline::TextStyle style;
    timeline::Karaoke karaoke = timeline::Karaoke::None;
    int spokenWord = -1;                    // the one being said, counted from 0
    size_t spokenLetters = 0;               // of it, how many were said: only for Karaoke::Sweep and Typing
    static constexpr int kSteps = 6;
    int step = kSteps;                      // how far the mark has come: only for Karaoke::Slide, Circled and Squiggle
    size_t characters = std::string::npos;  // how many are written already
    float maxWidth = 1;                     // in canvas heights, where lines break
    int detail = 1;                         // how much larger than needed at scale 1, to stay sharp
    Part part = Part::All;

    bool operator==(const TextSource&) const = default;
};

// A backdrop in one moment.
struct PatternSource {
    std::string pattern, warp;
    Color first, second, third;
    std::array<float, 3> dials{};
    float zoom = 1, turn = 0, line = 0, glow = 0, bend = 0, bendSize = 1;
    float seconds = 0;
};
PatternSource patternAt(const timeline::BackdropContent& backdrop, Micros time);

// A body: a form of model/forms.h, or a file.
struct ModelSource {
    std::string form;
    timeline::AssetId asset = timeline::AssetId::None;
    std::optional<MediaSource> picture;  // on its faces
    Color color;
    Vector size{1, 1, 1};                // at scale 1
    float shine = 0;
};

struct FramePlan;

// The layers of a group, drawn by themselves first.
struct GroupSource {
    std::shared_ptr<const FramePlan> plan;
};

using Source = std::variant<MediaSource, TextSource, ShapeSource, PatternSource, ModelSource, GroupSource>;

// ---------------------------------------------------------------- what is done with it
// An effect of the stack in this moment.
struct EffectNow {
    std::string id;
    float amount = 1;
    std::array<float, 3> dials{};
    Color color;
    float seconds = 0, left = 0;  // since it began, and until it ends
    float since = -1;             // since its last hit; below 0: it has no rhythm
    int count = 0;                // which hit that was
};

// Where the matte of a layer's picture is, and what is done with its edge.
struct MatteNow {
    std::string path;
    timeline::CutOut edge;
};

// Where a layer is in one moment, and all else about it that the movements of a clip change.
struct Stance {
    float x = 0, y = 0, scale = 1, rotation = 0, opacity = 1;
    bool flipX = false, flipY = false;
    float tiltX = 0, tiltY = 0;
    std::optional<Placement> placement;  // when there is depth; x, y, the rotation and the tilts are in it
    float stretchX = 1, stretchY = 1;     // of its width and height, besides the scale
    timeline::Slant slant;
    float stretched() const { return std::max(stretchX, stretchY); }  // the larger one: so fine it has to be drawn
    float blur = 0, shown = 1;
    // Of a text whose words or letters move on their own: where each is. Empty: they stay.
    std::vector<Pose> words, letters;
};

struct Layer : Stance {
    timeline::ClipId clip = timeline::ClipId::None;
    Source source;
    // The size at scale 1 in canvas heights; 0 for text, which is as large as it gets.
    float width = 0, height = 0;
    // While its movement is smeared: where it is from the opening of the shutter to its closing. Empty: it is sharp.
    std::vector<Stance> smear;
    timeline::Crop crop;
    Hold hold;            // against the trembling of the camera
    float aspect = 1;     // of the whole picture, before the crop
    timeline::Adjustments adjust;
    timeline::Grading grading;
    timeline::Styled filter;
    std::vector<EffectNow> effects;
    timeline::Mask mask;
    std::vector<ShapeSource::AreaPoint> maskArea;  // of a free one
    timeline::ChromaKey chroma;
    std::optional<MatteNow> matte;
    timeline::Solid solid;    // whether it is thick, and what is seen from behind
    bool showsMatte = false;  // in white what stays, in black what the key takes away
    timeline::Blend blend = timeline::Blend::Normal;
    float seconds = 0;    // since the clip began, for effects that move
    float backdrop = 0;   // over 0: the same picture, this blurred, fills the canvas behind it
};

struct DrawLayer {
    Layer layer;
};
struct DrawTransition {
    Layer from, to;
    std::string id;
    float progress = 0;
    bool isOver = false;  // over what is drawn already, and only where the two are; else over the whole canvas
};
// Changes everything drawn so far.
struct ApplyEffect {
    std::vector<EffectNow> effects;
    timeline::Styled filter;
    timeline::Adjustments adjust;
    timeline::Grading grading;
    float opacity = 1, seconds = 0;  // since the clip began
};

using Step = std::variant<DrawLayer, DrawTransition, ApplyEffect>;

struct FramePlan {
    Color background;
    View view;  // for the layers that have a placement
    bool isScene = false;  // the main track shows something, so the canvas is the frame of it all
    std::vector<Step> steps;
};

FramePlan planFrame(const timeline::Project& project, Micros time);

// How the picture of this video lies on the canvas, before a camera sees it; nothing for other clips.
std::optional<Ground> groundAt(const timeline::Project& project, const timeline::Clip& video, Micros time);
// Where a target is on the canvas. When no clip shows it then, where the nearest one shows it last; nothing when there is
// none at all. `clip` is preferred where more than one shows it.
std::optional<timeline::Spot> targetAt(const timeline::Project& project, timeline::TargetId target, timeline::ClipId clip, Micros time, float calm);
// What its pin does to a clip.
timeline::Carry carryAt(const timeline::Project& project, const timeline::Clip& clip, Micros time);

// One clip alone, to work on its green screen: as its file has it, or only what stays of it. Never in the movie.
struct Inspection {
    enum class Kind { None, Source, Matte };

    timeline::ClipId clip = timeline::ClipId::None;
    Kind kind = Kind::None;

    bool operator==(const Inspection&) const = default;
};
// The same plan when the clip is not in it.
FramePlan inspected(FramePlan plan, const Inspection& inspection);

// Where a layer stands in the scene, for who looks at the scene from outside.
struct Stand {
    timeline::ClipId clip = timeline::ClipId::None;
    Matrix body;                                  // from its own middle
    float width = 0, height = 0, thickness = 0;  // in canvas heights
};
struct Scene {
    View view;
    timeline::ClipId camera = timeline::ClipId::None;  // none: everybody looks from in front
    std::vector<Stand> stands;                         // without captions and what stays on the screen
};
Scene sceneAt(const timeline::Project& project, Micros time);

// The files a frame needs, with the times in them: to ask the decoders before drawing.
struct NeededFrame {
    timeline::ClipId clip;
    MediaSource source;
};
std::vector<NeededFrame> neededFrames(const FramePlan& plan);
std::vector<timeline::AssetId> neededModels(const FramePlan& plan);
std::vector<timeline::AssetId> neededLuts(const FramePlan& plan);
bool hasBodies(const FramePlan& plan);

// A group of loose layers may reach over the edges of its canvas and is not cut off there: the same plan with everything
// `times` as small, for a canvas that much larger. Nothing when all of it lies inside, or when it is a scene of its own.
std::optional<FramePlan> planWithRoom(const FramePlan& plan, float canvasAspect, float times);

}  // namespace kortavo::render
