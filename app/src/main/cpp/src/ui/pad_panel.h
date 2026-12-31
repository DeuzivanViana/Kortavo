#pragma once

#include <array>
#include <span>

#include "ui/panel.h"

namespace kortavo::ui {

// What a finger does on the pad: the numbers it moves, across and down, by their ids in timeline/properties.cpp.
struct PadWay {
    enum class Kind { Move, Size, Turn, Tilt, Slant, Slide };

    Kind kind;
    std::string_view label, hint;
    std::array<std::string_view, 2> ids;  // the second may be empty
    float edge = 1;                       // the value at the edge of the pad
};

// A panel where numbers are changed by dragging in an area, with their values beside it. A value can be typed, and
// dragged to the left and the right.
class PadPanel : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    void drawOver(Painter&, const Rect& movie) override { movieHeight_ = std::max(movie.h, 1.0f); }

protected:
    void drawPadLayout(Painter& p, Rect rect, std::span<const PadWay> ways);

    // One number: its name, the value to type, and the diamond.
    void drawValue(Painter& p, Rect rect, const timeline::Property& property);
    void drawPad(Painter& p, const Rect& rect, const PadWay& way);

    float valueOf(std::string_view id) const { return timeline::property(id).of(clip())->at(local()); }
    // Within what the property allows. In a scene things may already stand further away than that.
    static void setWithin(timeline::Clip& clip, std::string_view id, Micros time, float value);
    // The value of a number that sticks to `to` when it comes near; the phone ticks when it gets there.
    float stuck(float value, float to, float reach);
    void tickWhenStuck();

    float pace_ = 1;       // of the numbers, for a finger that moves
    bool sticks_ = true;   // they stop where they are straight
    float movieHeight_ = 1;  // on the screen

private:
    void drag(const PadWay& way, Point at, Point delta, Point middle, float unit);

    size_t way_ = 0;
    // While a finger moves.
    Point start_, last_;
    float turned_ = 0;
    bool held_ = false;  // the clip is locked
    int stuck_ = 0, stuckBefore_ = 0;  // how many numbers are, and were with the last move
};

}  // namespace kortavo::ui
