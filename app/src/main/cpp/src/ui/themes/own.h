// The first themes of the program: greys that are warm by a hair with a sage green, and others.
#pragma once

#include <array>

#include "ui/palette.h"

namespace kortavo::ui {

inline constexpr Palette kDark{
    .background = Color::fromHex(0x111111),
    .surface = Color::fromHex(0x1A1A1A),
    .raised = Color::fromHex(0x272726),
    .line = Color::fromHex(0x3A3A38),
    .faint = Color::fromHex(0x6B6A67),
    .muted = Color::fromHex(0x9C9A96),
    .text = Color::fromHex(0xE9E7E3),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0xA6CDBD),
    .onAccent = Color::fromHex(0x10201A),
    .stage = Color::fromHex(0x080808),
    .danger = Color::fromHex(0xE5786F),
};

inline constexpr Palette kLight{
    .background = Color::fromHex(0xF7F6F4),
    .surface = Color::fromHex(0xFFFFFF),
    .raised = Color::fromHex(0xECEAE6),
    .line = Color::fromHex(0xD6D3CD),
    .faint = Color::fromHex(0x9B9892),
    .muted = Color::fromHex(0x6E6B66),
    .text = Color::fromHex(0x242321),
    .bright = Color::fromHex(0x0C0C0B),
    .accent = Color::fromHex(0x3B7564),
    .onAccent = Color::fromHex(0xF8FBF9),
    .stage = Color::fromHex(0xDFDCD7),
    .danger = Color::fromHex(0xC0463C),
};

inline constexpr Palette kMidnight{
    .background = Color::fromHex(0x000000),
    .surface = Color::fromHex(0x0A0D14),
    .raised = Color::fromHex(0x171C27),
    .line = Color::fromHex(0x2A3140),
    .faint = Color::fromHex(0x626B7C),
    .muted = Color::fromHex(0x8E97A8),
    .text = Color::fromHex(0xE6EAF2),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0x7FA8FF),
    .onAccent = Color::fromHex(0x08122A),
    .stage = Color::fromHex(0x000000),
    .danger = Color::fromHex(0xF0776E),
};

inline constexpr Palette kStudio{
    .background = Color::fromHex(0x17181A),
    .surface = Color::fromHex(0x202225),
    .raised = Color::fromHex(0x2D3033),
    .line = Color::fromHex(0x42464A),
    .faint = Color::fromHex(0x757A82),
    .muted = Color::fromHex(0xA1A6AD),
    .text = Color::fromHex(0xECEDEE),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0xF2B155),
    .onAccent = Color::fromHex(0x2A1B03),
    .stage = Color::fromHex(0x0D0E0F),
    .danger = Color::fromHex(0xEE7B70),
};

inline constexpr Palette kViolet{
    .background = Color::fromHex(0x120F1A),
    .surface = Color::fromHex(0x1B1726),
    .raised = Color::fromHex(0x292338),
    .line = Color::fromHex(0x3D3552),
    .faint = Color::fromHex(0x756C8E),
    .muted = Color::fromHex(0xA39ABB),
    .text = Color::fromHex(0xECE8F6),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0xC3A6FF),
    .onAccent = Color::fromHex(0x1D0F38),
    .stage = Color::fromHex(0x0A0810),
    .danger = Color::fromHex(0xF07F86),
};

inline constexpr Palette kOcean{
    .background = Color::fromHex(0x0B1418),
    .surface = Color::fromHex(0x111D23),
    .raised = Color::fromHex(0x1C2C34),
    .line = Color::fromHex(0x2F444E),
    .faint = Color::fromHex(0x607783),
    .muted = Color::fromHex(0x93A9B4),
    .text = Color::fromHex(0xE2EDF1),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0x5CD0E6),
    .onAccent = Color::fromHex(0x04222A),
    .stage = Color::fromHex(0x060C0F),
    .danger = Color::fromHex(0xF27F74),
};

inline constexpr Palette kRose{
    .background = Color::fromHex(0x171114),
    .surface = Color::fromHex(0x211A1E),
    .raised = Color::fromHex(0x31262C),
    .line = Color::fromHex(0x493A42),
    .faint = Color::fromHex(0x80707A),
    .muted = Color::fromHex(0xAD9DA6),
    .text = Color::fromHex(0xF3E9EE),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0xFF9EC4),
    .onAccent = Color::fromHex(0x3A0B20),
    .stage = Color::fromHex(0x0D090B),
    .danger = Color::fromHex(0xF2705E),
};

inline constexpr Palette kContrast{
    .background = Color::fromHex(0x000000),
    .surface = Color::fromHex(0x0D0D0D),
    .raised = Color::fromHex(0x262626),
    .line = Color::fromHex(0x6E6E6E),
    .faint = Color::fromHex(0x9A9A9A),
    .muted = Color::fromHex(0xD0D0D0),
    .text = Color::fromHex(0xFFFFFF),
    .bright = Color::fromHex(0xFFFFFF),
    .accent = Color::fromHex(0xFFE14D),
    .onAccent = Color::fromHex(0x000000),
    .stage = Color::fromHex(0x000000),
    .danger = Color::fromHex(0xFF8A80),
};

inline constexpr Palette kPaper{
    .background = Color::fromHex(0xF3ECDD),
    .surface = Color::fromHex(0xFBF6EA),
    .raised = Color::fromHex(0xE8DFCB),
    .line = Color::fromHex(0xD3C7AE),
    .faint = Color::fromHex(0x9C907A),
    .muted = Color::fromHex(0x685E4A),
    .text = Color::fromHex(0x2A241A),
    .bright = Color::fromHex(0x120E07),
    .accent = Color::fromHex(0x8C4F25),
    .onAccent = Color::fromHex(0xFFF8EE),
    .stage = Color::fromHex(0xDDD2BB),
    .danger = Color::fromHex(0xB23A2F),
};

inline constexpr Palette kSky{
    .background = Color::fromHex(0xF1F5FA),
    .surface = Color::fromHex(0xFFFFFF),
    .raised = Color::fromHex(0xE3EAF3),
    .line = Color::fromHex(0xC8D3E0),
    .faint = Color::fromHex(0x8A97A8),
    .muted = Color::fromHex(0x586575),
    .text = Color::fromHex(0x1B2430),
    .bright = Color::fromHex(0x05090F),
    .accent = Color::fromHex(0x2A62BF),
    .onAccent = Color::fromHex(0xF7FAFF),
    .stage = Color::fromHex(0xD5DEE9),
    .danger = Color::fromHex(0xBF3B3B),
};

inline constexpr std::array kOwnThemes{
    ThemeEntry{"dark", "Dark", kDark},          ThemeEntry{"light", "Light", kLight}, ThemeEntry{"studio", "Studio", kStudio},       ThemeEntry{"midnight", "Midnight", kMidnight},
    ThemeEntry{"violet", "Violet", kViolet},    ThemeEntry{"ocean", "Ocean", kOcean}, ThemeEntry{"rose", "Rose", kRose},             ThemeEntry{"paper", "Paper", kPaper},
    ThemeEntry{"sky", "Sky", kSky},             ThemeEntry{"contrast", "Contrast", kContrast},
};

}  // namespace kortavo::ui
