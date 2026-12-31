// The look, in one place. Each palette has greys and one color for what to press and what is on. The clips on the timeline
// have muted colors of their own. Lengths are in layout units (see Viewport).
#pragma once

#include <array>
#include <string_view>

#include "timeline/project.h"
#include "ui/palette.h"
#include "ui/abyss_themes.h"
#include "ui/black_themes.h"
#include "ui/blood_themes.h"
#include "ui/core_themes.h"
#include "ui/ir_themes.h"
#include "ui/own_themes.h"

namespace kortavo::ui {

// To choose from in the settings. Without a choice it is dark or light, as the phone. A new theme is a line in the file of
// its family, a new family a file and a line here; tests/ui_test.cpp checks that all can be read.
inline constexpr std::array kThemeFamilies{
    ThemeFamily{"Kortavo", kOwnThemes}, ThemeFamily{"Core", kCoreThemes},   ThemeFamily{"Black", kBlackThemes},
    ThemeFamily{"IR", kIrThemes},       ThemeFamily{"Blood", kBloodThemes}, ThemeFamily{"Abyss", kAbyssThemes},
};

namespace theme {
// The palette everything is drawn with. Only the thread of the screen draws, and changes it between two frames.
inline Palette now = kDark;
// By its id; one that is unknown or empty is as the phone.
inline const Palette& named(std::string_view id, bool phoneIsDark) {
    for (const ThemeFamily& family : kThemeFamilies) {
        for (const ThemeEntry& entry : family.themes) {
            if (entry.id == id) return entry.palette;
        }
    }
    return phoneIsDark ? kDark : kLight;
}
}  // namespace theme

namespace color {
inline const Color& background = theme::now.background;
inline const Color& surface = theme::now.surface;
inline const Color& raised = theme::now.raised;
inline const Color& line = theme::now.line;
inline const Color& faint = theme::now.faint;
inline const Color& muted = theme::now.muted;
inline const Color& text = theme::now.text;
inline const Color& bright = theme::now.bright;
inline const Color& accent = theme::now.accent;
inline const Color& onAccent = theme::now.onAccent;
inline const Color& stage = theme::now.stage;
inline const Color& danger = theme::now.danger;
// The same in both: they lie over pictures and clips.
constexpr Color onPicture = Color::fromHex(0xFFFFFF);
constexpr Color dim{0, 0, 0, 150};
constexpr Color key = Color::fromHex(0xE8C98A);  // keyframes and beats
constexpr Color marker = Color::fromHex(0xF0564E);
}  // namespace color

constexpr Color colorOf(timeline::TrackKind kind) {
    switch (kind) {
        case timeline::TrackKind::Main: return Color::fromHex(0x4A4A48);
        case timeline::TrackKind::Overlay: return Color::fromHex(0x625D7C);
        case timeline::TrackKind::Effect: return Color::fromHex(0x7D586B);
        case timeline::TrackKind::Text: return Color::fromHex(0x7F6F52);
        case timeline::TrackKind::Caption: return Color::fromHex(0x506B85);
        case timeline::TrackKind::Audio: return Color::fromHex(0x4A7068);
    }
    return Color::fromHex(0x4A4A48);
}

namespace radius {
constexpr float small = 6, medium = 9, large = 14;
}  // namespace radius

namespace size {
constexpr float bar = 44;
constexpr float icon = 20;
constexpr float gutter = 12;
constexpr float button = 36;
constexpr float face = 34, chip = 30;  // what is seen of a button and of a chip is never higher; what is touched may be
constexpr float toolbar = 54;
}  // namespace size

}  // namespace kortavo::ui
