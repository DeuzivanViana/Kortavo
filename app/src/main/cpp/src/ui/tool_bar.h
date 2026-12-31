#pragma once

#include <map>
#include <utility>
#include <vector>

#include "studio/importer.h"
#include "ui/desk.h"
#include "ui/painter.h"

namespace kortavo::ui {

struct Tool;

// The buttons at the bottom: those of the selected clip, or those that add something. A new tool is one entry of the
// table in tool_bar.cpp.
class ToolBar {
public:
    explicit ToolBar(Desk& desk) : desk_(desk) {}

    void draw(Painter& p, const Rect& rect);
    // What the button with this icon does, when it is among those there are now. False: it is not.
    bool press(Icon icon);

private:
    std::vector<const Tool*> fitting() const;
    void drawTool(Painter& p, const Rect& place, Icon icon, std::string_view label, Color ink, Painter::Action action);

    Desk& desk_;
    // Each set of buttons stays where it was left; clips have one for each kind of track and of content.
    Scroll project_, choosing_;
    std::map<std::pair<timeline::TrackKind, size_t>, Scroll> clips_;
};

// Videos and photos, chosen in the window of the phone, which also knows other apps and memory cards.
void importFiles(Desk& desk, studio::ImportAs as);
void addBodies(Desk& desk);  // 3D files
void dressBody(Desk& desk);  // a photo or a video on the faces of the selected body
// The same as the button for that section: overlay, text or audio.
void addTo(Desk& desk, timeline::TrackKind kind);

}  // namespace kortavo::ui
