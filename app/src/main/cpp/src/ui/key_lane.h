#pragma once

#include "studio/session.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The time of the selected clip with the keyframes of its place and turns taken together: goes from one to the next, sets
// one of all of them, and makes the way through them flow.
class KeyLane {
public:
    static constexpr float kHeight = 34;  // units

    explicit KeyLane(studio::Session& session) : session_(session) {}

    void draw(Painter& p, Rect rect);

private:
    studio::Session& session_;
    Micros from_ = 0;  // where the playhead was when the finger came down
};

}  // namespace kortavo::ui
