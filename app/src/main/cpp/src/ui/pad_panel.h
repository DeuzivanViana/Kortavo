#pragma once

#include <array>
#include <span>

#include "ui/panel.h"

namespace kortavo::ui {

// What a finger does on the pad: the numbers it moves, across and down, by their ids in timeline/properties.cpp.
struct PadWay {
    enum class Kind { Move, Size, Turn, Tilt, Slide };

    Kind kind;
    std::string_view label, hint;
    std::array<std::string_view, 2> ids;  // the second may be empty
    float edge = 1;                       // the value at the edge of the pad
};

// A panel where numbers are changed by dragging in an area, with their values beside it.
class PadPanel : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    void drawOver(Painter&, const Rect& movie) override { movieHeight_ = std::max(movie.h, 1.0f); }

protected:
    void drawPadLayout(Painter& p, Rect rect, std::span<const PadWay> ways);

    // One number: its name, the value to type, and the diamond.
    void drawValue(Painter& p, Rect rect, const timeline::Property& property);

private:
    void drawPad(Painter& p, const Rect& rect, const PadWay& way);
    void drag(const PadWay& way, Point at, Point delta, Point middle, float unit);
    float valueOf(std::string_view id) const { return timeline::property(id).of(clip())->at(local()); }

    size_t way_ = 0;
    float movieHeight_ = 1;  // on the screen
    // While a finger moves.
    Point start_, last_;
    float turned_ = 0;
};

}  // namespace kortavo::ui
