#pragma once

#include <array>
#include <functional>
#include <string>

#include "timeline/easing.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The way from one keyframe to the next as a curve over the time, on a grid that tells both, with two handles to drag; and
// how fast it goes, faintly.
class EaseCurve {
public:
    struct Shown {
        timeline::Easing easing;
        std::array<std::string, 3> levels;  // what is read at the beginning, half way, and at the end
        Micros from = 0, to = 0, now = 0;   // the keyframes and the playhead, in the clip
    };

    // `change` gets every curve a finger makes, and `release` tells that it is gone.
    void draw(Painter& p, const Rect& rect, const Shown& shown, const std::function<void(const timeline::Easing&)>& change, const std::function<void()>& release);

private:
    timeline::Easing held_;  // while a finger moves
};

}  // namespace kortavo::ui
