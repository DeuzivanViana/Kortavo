#pragma once

#include <algorithm>

#include "ui/painter.h"

namespace kortavo::ui {

// An icon over its name, as one of the tabs of a computer's window.
inline void drawIconTab(Painter& p, const Rect& place, Icon icon, std::string_view name, bool on, Painter::Action action) {
    Rect inner = place.inset(p.u(1), std::max((place.h - p.u(38)) / 2, 0.0f));
    if (on) p.canvas.fill(place.inset(p.u(3), p.u(2)), color::raised, p.u(radius::small));
    p.answer(place.inset(p.u(3), p.u(2)), p.u(radius::small));
    const Color ink = on ? color::accent : color::muted;
    p.icon(inner.cutTop(p.u(22)), icon, ink);
    p.label(inner, name, Font::Small, ink, Side::Center);
    p.onTap(place, std::move(action));
}

// A name with a line below the one that is open.
inline void drawWordTab(Painter& p, const Rect& place, std::string_view name, bool on, Painter::Action action) {
    p.answer(place.inset(p.u(2), p.u(6)), p.u(radius::small));
    p.label(place, name, Font::Body, on ? color::text : color::muted, Side::Center);
    if (on) p.canvas.fill({place.center().x - p.u(12), place.bottom() - p.u(3), p.u(24), p.u(2)}, color::accent, p.u(1));
    p.onTap(place, std::move(action));
}

}  // namespace kortavo::ui
