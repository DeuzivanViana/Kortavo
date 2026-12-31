#pragma once

#include <functional>
#include <optional>

#include "studio/session.h"
#include "ui/painter.h"

namespace kortavo::ui {

// A pipette for the picture on the preview: a finger looks for a place under a magnifier, and lets go of it to choose.
class ColorDropper {
public:
    bool isOn() const { return isOn_; }
    void start(studio::Session& session);
    void stop();
    // While it is on, over the preview. `picked` gets the color, and the pipette is off then.
    void drawOver(Painter& p, const Rect& movie, studio::Session& session, std::function<void(Color)> picked);

private:
    void look(studio::Session& session, const Rect& movie);  // at the picture there is now
    Color colorAt(Point at, const Rect& movie) const;
    void drawLens(Painter& p, const Rect& movie, unsigned texture) const;

    bool isOn_ = false;
    Pixels picture_;
    std::optional<Point> finger_;
};

}  // namespace kortavo::ui
