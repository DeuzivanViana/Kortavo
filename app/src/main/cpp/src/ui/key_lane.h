#pragma once

#include "ui/desk.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The time of the selected clip with the keyframes of its place and turns taken together: goes from one to the next, sets
// one of all of them, and opens the panel for the way through them.
class KeyLane {
public:
    static constexpr float kHeight = 34;  // units

    // `opensWay` is false in that panel itself.
    explicit KeyLane(Desk& desk, bool opensWay = true) : desk_(desk), session_(desk.session()), opensWay_(opensWay) {}

    void draw(Painter& p, Rect rect);

private:
    Desk& desk_;
    studio::Session& session_;
    bool opensWay_;
    Micros from_ = 0;  // where the playhead was when the finger came down
};

}  // namespace kortavo::ui
