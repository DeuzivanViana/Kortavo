#pragma once

#include "ui/painter.h"

namespace kortavo::ui {

// What a job shows of itself below its bar, for work that has more to tell than how much is done.
class JobView {
public:
    virtual ~JobView() = default;

    // How much it would like to have. It may get less.
    virtual float height(const Painter& p) const = 0;
    virtual void draw(Painter& p, Rect rect) = 0;
};

}  // namespace kortavo::ui
