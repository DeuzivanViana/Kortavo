#pragma once

#include "ui/painter.h"

namespace kortavo::ui {

inline constexpr float kMagnified = 4;

// The movie around `from`, a place on the preview, four times as large. `more` draws what belongs over it.
template <typename More>
void drawMagnifier(Painter& p, const Rect& rect, unsigned texture, const Rect& movie, Point from, More more) {
    const Painter::Clipped clipped = p.clip(rect);
    p.canvas.fill(rect, color::stage, 0);
    const Point to = rect.center();
    const Rect large{to.x + (movie.x - from.x) * kMagnified, to.y + (movie.y - from.y) * kMagnified, movie.w * kMagnified, movie.h * kMagnified};
    if (texture != 0) p.canvas.movie(texture, large);
    more();
    // A frame in the color of the panel, wide enough to cover the corners of all that.
    const float round = p.u(radius::large);
    p.canvas.outline(rect.inset(-round, -round), color::surface, 2 * round, round);
    p.canvas.outline(rect, color::line, round, p.u(1));
}

}  // namespace kortavo::ui
