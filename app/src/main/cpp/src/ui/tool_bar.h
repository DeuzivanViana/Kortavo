#pragma once

#include "ui/desk.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The buttons at the bottom: those of the selected clip, or those that add something. A new tool is one entry of the
// table in tool_bar.cpp.
class ToolBar {
public:
    explicit ToolBar(Desk& desk) : desk_(desk) {}

    void draw(Painter& p, const Rect& rect);

private:
    void drawTool(Painter& p, const Rect& place, Icon icon, std::string_view label, Color ink, Painter::Action action);

    Desk& desk_;
    Scroll scroll_;
    timeline::ClipId shownFor_ = timeline::ClipId::None;
};

// Chooses files and puts them on the main track.
void addMedia(Desk& desk);
void addBodies(Desk& desk);  // 3D files
void dressBody(Desk& desk);  // a photo or a video on the faces of the selected body
// The same as the button for that section: overlay, text or audio.
void addTo(Desk& desk, timeline::TrackKind kind);

}  // namespace kortavo::ui
