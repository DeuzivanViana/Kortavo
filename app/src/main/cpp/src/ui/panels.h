// The panels of the editor. Each is made here by name; what they are made of is nobody else's business.
#pragma once

#include <memory>

#include "edit/places.h"
#include "ui/panel.h"

namespace kortavo::ui::panels {

using PanelPtr = std::unique_ptr<Panel>;

// ---------------------------------------------------------------- the selected clip: clip_panels.cpp
PanelPtr speed(Desk& desk);
PanelPtr volume(Desk& desk);
PanelPtr cleanVoice(Desk& desk);  // voice_panel.cpp
PanelPtr steady(Desk& desk);
PanelPtr animation(Desk& desk);
PanelPtr blend(Desk& desk);

// ---------------------------------------------------------------- its place, size and turn: transform_panel.cpp
PanelPtr transform(Desk& desk);

// ---------------------------------------------------------------- what moves in a video: follow_panels.cpp
PanelPtr follow(Desk& desk);  // the selected layer goes along with it
// To find it in this video. A layer, if any, is pinned to it then.
PanelPtr target(Desk& desk, timeline::ClipId video, timeline::ClipId layer = timeline::ClipId::None);

// ---------------------------------------------------------------- its picture: look_panels.cpp
PanelPtr filter(Desk& desk);
PanelPtr adjust(Desk& desk);  // adjust_panel.cpp
PanelPtr crop(Desk& desk);
PanelPtr mask(Desk& desk);
PanelPtr chromaKey(Desk& desk);  // chroma_panel.cpp
PanelPtr cutOut(Desk& desk);     // cut_out_panel.cpp
PanelPtr solid(Desk& desk);      // thickness, sides and back of a flat layer: solid_panel.cpp
PanelPtr transition(Desk& desk);  // to the clip after it

// ---------------------------------------------------------------- the selected clip, or all chosen ones: together_panels.cpp
PanelPtr pasteLook(Desk& desk);
PanelPtr levels(Desk& desk);

// ---------------------------------------------------------------- any color: color_panel.cpp
// Each choice goes to `pick`, which belongs to the panel this one lies over. When the color is that of a green screen, the
// pipette takes it from the file of `source`, not from the movie.
PanelPtr color(Desk& desk, Color now, std::function<void(Color)> pick, timeline::ClipId source = timeline::ClipId::None);

// ---------------------------------------------------------------- its stack of effects: effect_panel.cpp
PanelPtr effect(Desk& desk);

// ---------------------------------------------------------------- all that moves: key_panel.cpp
PanelPtr keyframes(Desk& desk);
PanelPtr way(Desk& desk);  // of a place and its turns through their keyframes: way_panel.cpp

// ---------------------------------------------------------------- vector shapes: shape_panels.cpp
PanelPtr shapes(Desk& desk);  // to choose from
PanelPtr shape(Desk& desk);   // the selected one
PanelPtr draw(Desk& desk);    // with a finger on the preview
PanelPtr pen(Desk& desk);     // point after point: pen_panel.cpp

// ---------------------------------------------------------------- what has depth: space_panels.cpp
PanelPtr bodies(Desk& desk);  // to choose from
PanelPtr body(Desk& desk);    // the selected one
PanelPtr camera(Desk& desk);  // the selected one: camera_panel.cpp
PanelPtr scene(Desk& desk);   // where the selected clip stands: scene_panel.cpp

// ---------------------------------------------------------------- the points of a path: point_panel.cpp
// Of the selected shape or text, which becomes a path first when it is none.
void editPoints(Desk& desk);
// The same for the mask of the selected clip, which has to be a free one.
void editMaskPoints(Desk& desk);

// ---------------------------------------------------------------- text: text_panels.cpp
PanelPtr text(Desk& desk, bool writing);
// What a new text says until the user writes: the first letter takes its place.
inline constexpr char kNewText[] = "Your text";

// ---------------------------------------------------------------- captions: caption_panels.cpp
PanelPtr captions(Desk& desk);
PanelPtr writeCaptions(Desk& desk);  // by a recognizer
PanelPtr translate(Desk& desk, const std::string& from);

// ---------------------------------------------------------------- pictures: backdrop_panels.cpp
PanelPtr backdrops(Desk& desk);      // to choose from
PanelPtr backdropsOver(Desk& desk);  // the same, over the main track
PanelPtr backdrop(Desk& desk);       // the selected one

// ---------------------------------------------------------------- videos, photos and backgrounds to add: media_panel.cpp
PanelPtr addMedia(Desk& desk);
PanelPtr addOverlay(Desk& desk);    // over the main track
PanelPtr replaceMedia(Desk& desk);  // of the selected clip
PanelPtr fillPlaces(Desk& desk, std::vector<edit::Place> places);  // one after the other

// ---------------------------------------------------------------- another movie out of this edit: swap_panel.cpp
PanelPtr swapMedia(Desk& desk);

// ---------------------------------------------------------------- the project: project_panels.cpp
PanelPtr canvas(Desk& desk);
PanelPtr voice(Desk& desk);
PanelPtr rhythm(Desk& desk);  // rhythm_panel.cpp
// Of the main track, or of the selected clip alone: silence_panel.cpp
PanelPtr silences(Desk& desk);
PanelPtr clipSilences(Desk& desk);
// The pages of ui/library.h that are nowhere else: library_panels.cpp
PanelPtr sounds(Desk& desk);
PanelPtr texts(Desk& desk);
PanelPtr effects(Desk& desk);
PanelPtr filters(Desk& desk);
PanelPtr transitions(Desk& desk);
PanelPtr more(Desk& desk);
PanelPtr shortcuts(Desk& desk);  // of the keyboard: shortcut_panel.cpp
PanelPtr utilities(Desk& desk);
// The utilities as a menu that opens at `at`.
Dialog projectMenu(Desk& desk, Point at);
void goToTime(Desk& desk);  // asks for one

}  // namespace kortavo::ui::panels
