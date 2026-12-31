#pragma once

#include "storage/preferences.h"
#include "ui/painter.h"

namespace kortavo::ui {

// How large the parts of panels and settings are, as the user wants them.
constexpr Density densityOf(storage::Preferences::Controls controls) {
    switch (controls) {
        case storage::Preferences::Controls::Compact: return {0.86f, 11, Font::Dense};
        case storage::Preferences::Controls::Medium: return {0.93f, 13, Font::Dense};
        case storage::Preferences::Controls::Large: break;
    }
    return {};
}

}  // namespace kortavo::ui
