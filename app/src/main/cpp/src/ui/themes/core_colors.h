// How the colors of core-theme, which is for code editors, become those of this program.
#pragma once

#include <cstdint>

#include "ui/palette.h"

namespace kortavo::ui {

// In brackets: their names over there.
struct CoreColors {
    uint32_t background, surface, raised, line;  // bg, bg_1, bg_3, line_nr
    uint32_t faint, muted, text;                 // fg_3, fg_2, fg
    uint32_t accent, danger;                     // teal, which is the accent whatever its color, and red
    uint32_t stage;                              // the darker of bg_dim and bg
};

// About how much light a color gives, 0 to 1.
constexpr float lightOf(Color color) {
    const auto part = [](uint8_t value) { return static_cast<float>(value) / 255 * static_cast<float>(value) / 255; };
    return 0.2126f * part(color.r) + 0.7152f * part(color.g) + 0.0722f * part(color.b);
}

constexpr ThemeEntry coreTheme(std::string_view id, std::string_view label, const CoreColors& colors) {
    const Color background = Color::fromHex(colors.background), accent = Color::fromHex(colors.accent), white = Color::fromHex(0xFFFFFF);
    // On the accent whichever is easier to read.
    const float light = lightOf(accent) + 0.05f;
    const bool darkInk = light / (lightOf(background) + 0.05f) >= 1.05f / light;
    return {id, label, {.background = background,
                        .surface = Color::fromHex(colors.surface),
                        .raised = Color::fromHex(colors.raised),
                        .line = Color::fromHex(colors.line),
                        .faint = Color::fromHex(colors.faint),
                        .muted = Color::fromHex(colors.muted),
                        .text = Color::fromHex(colors.text),
                        .bright = white,
                        .accent = accent,
                        .onAccent = darkInk ? background : white,
                        .stage = Color::fromHex(colors.stage),
                        .danger = Color::fromHex(colors.danger)}};
}

}  // namespace kortavo::ui
