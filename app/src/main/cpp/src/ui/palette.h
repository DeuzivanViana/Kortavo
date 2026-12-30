#pragma once

#include <span>
#include <string_view>

#include "base/color.h"

namespace kortavo::ui {

struct Palette {
    Color background, surface, raised, line, faint, muted, text;
    Color bright;    // the strongest there is, on the interface
    Color accent;    // what to press, what is on
    Color onAccent;  // on top of it
    Color stage;     // around the movie
    Color danger;
};

struct ThemeEntry {
    std::string_view id, label;
    Palette palette;
};
// Themes that belong together, with a title of their own in the settings.
struct ThemeFamily {
    std::string_view label;
    std::span<const ThemeEntry> themes;
};

}  // namespace kortavo::ui
