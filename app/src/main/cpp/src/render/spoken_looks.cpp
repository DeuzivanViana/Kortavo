#include "render/spoken_looks.h"

#include <array>
#include <utility>

namespace kortavo::render {
namespace {

using timeline::Karaoke;

struct Look {
    std::string_view id, label, font;
    uint32_t color;
    float outline, shadow;
    bool uppercase;
    uint32_t highlight;  // of the word being said
    Karaoke way;
    std::string_view in;  // how all of it arrives; empty: at once, for captions that follow each other fast
    int hundredths;       // of a second, for that
    float glow = 0;
    uint32_t glowColor = 0xFFFFFF;
    uint32_t outlineColor = 0x121212;
    uint32_t shadowColor = 0;
    bool italic = false;
};

constexpr Look kLooks[] = {
    {.id = "beat", .label = "Beat", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.04f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Jump, .in = "", .hundredths = 0},
    {.id = "hop", .label = "Hop", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0, .uppercase = false, .highlight = 0xFF7AB8, .way = Karaoke::Jump, .in = "", .hundredths = 0, .outlineColor = 0x3A1030},
    {.id = "spring", .label = "Spring", .font = "luckiest", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.06f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Jump, .in = "words-pop", .hundredths = 35},
    {.id = "hoops", .label = "Hoops", .font = "bangers", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0.06f, .uppercase = true, .highlight = 0xFF8A3D, .way = Karaoke::Jump, .in = "", .hundredths = 0, .shadowColor = 0x7A2A00},
    {.id = "pill-yellow", .label = "Yellow pill", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFE14A, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-green", .label = "Green pill", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-pink", .label = "Pink pill", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0xFF5C9E, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-blue", .label = "Blue pill", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0x2F7FF0, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-white", .label = "White pill", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.06f, .uppercase = true, .highlight = 0xFFFFFF, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-hop", .label = "Hopping pill", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0xFFC234, .way = Karaoke::PillJump, .in = "", .hundredths = 0},
    {.id = "pill-mint", .label = "Mint hop", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0x7FE8C8, .way = Karaoke::PillJump, .in = "", .hundredths = 0},
    {.id = "pill-lilac", .label = "Lilac hop", .font = "righteous", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xB79CFF, .way = Karaoke::PillJump, .in = "", .hundredths = 0},
    {.id = "box-red", .label = "Red box", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.04f, .uppercase = true, .highlight = 0xD8232A, .way = Karaoke::Box, .in = "", .hundredths = 0},
    {.id = "box-blue", .label = "Blue box", .font = "archivo", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = false, .highlight = 0x2459E0, .way = Karaoke::Box, .in = "", .hundredths = 0},
    {.id = "box-orange", .label = "Orange box", .font = "anton", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = true, .highlight = 0xF26B1D, .way = Karaoke::Box, .in = "", .hundredths = 0},
    {.id = "box-teal", .label = "Teal box", .font = "bebas", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0x0E8F85, .way = Karaoke::Box, .in = "", .hundredths = 0},
    {.id = "box-swing", .label = "Swinging box", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.06f, .shadow = 0, .uppercase = true, .highlight = 0x8A56E8, .way = Karaoke::BoxTilt, .in = "", .hundredths = 0},
    {.id = "box-punch", .label = "Punch box", .font = "anton", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = true, .highlight = 0xE0322B, .way = Karaoke::BoxTilt, .in = "", .hundredths = 0},
    {.id = "box-play", .label = "Playful box", .font = "luckiest", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0x18A999, .way = Karaoke::BoxTilt, .in = "", .hundredths = 0},
    {.id = "line-yellow", .label = "Underlined", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFE14A, .way = Karaoke::Underline, .in = "", .hundredths = 0},
    {.id = "line-red", .label = "Red line", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = true, .highlight = 0xFF4B3E, .way = Karaoke::Underline, .in = "", .hundredths = 0},
    {.id = "line-elegant", .label = "Fine line", .font = "playfair", .color = 0xFFF6E5, .outline = 0, .shadow = 0.04f, .uppercase = false, .highlight = 0xD9A441, .way = Karaoke::Underline, .in = "fade", .hundredths = 25},
    {.id = "line-neon", .label = "Neon line", .font = "orbitron", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0x12C8FF, .way = Karaoke::Underline, .in = "", .hundredths = 0, .glow = 0.2f, .glowColor = 0x12C8FF},
    {.id = "frame-white", .label = "Frame", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFFFFF, .way = Karaoke::Frame, .in = "", .hundredths = 0},
    {.id = "frame-gold", .label = "Gold frame", .font = "playfair", .color = 0xFFF1B8, .outline = 0, .shadow = 0.04f, .uppercase = false, .highlight = 0xE0B04A, .way = Karaoke::Frame, .in = "", .hundredths = 0},
    {.id = "frame-game", .label = "Game frame", .font = "pixel", .color = 0xFFFFFF, .outline = 0, .shadow = 0.08f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Frame, .in = "", .hundredths = 0},
    {.id = "frame-tech", .label = "Tech frame", .font = "orbitron", .color = 0xE8FDFF, .outline = 0, .shadow = 0, .uppercase = true, .highlight = 0x12C8FF, .way = Karaoke::Frame, .in = "", .hundredths = 0, .glow = 0.15f, .glowColor = 0x0B6E9E},
    {.id = "glow-pink", .label = "Pink glow", .font = "fredoka", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0xFF2FB9, .way = Karaoke::Glow, .in = "", .hundredths = 0},
    {.id = "glow-blue", .label = "Blue glow", .font = "orbitron", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0x12A8FF, .way = Karaoke::Glow, .in = "", .hundredths = 0},
    {.id = "glow-fire", .label = "Fire", .font = "anton", .color = 0xFFF3D6, .outline = 0, .shadow = 0, .uppercase = true, .highlight = 0xFF6A1A, .way = Karaoke::Glow, .in = "", .hundredths = 0},
    {.id = "glow-lime", .label = "Lime glow", .font = "righteous", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0x8CFF3D, .way = Karaoke::Glow, .in = "", .hundredths = 0},
    {.id = "trail-green", .label = "Green trail", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0.04f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Trail, .in = "", .hundredths = 0},
    {.id = "trail-gold", .label = "Gold trail", .font = "playfair", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFC94A, .way = Karaoke::Trail, .in = "", .hundredths = 0},
    {.id = "trail-sky", .label = "Sky trail", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.06f, .uppercase = false, .highlight = 0x6CC8FF, .way = Karaoke::Trail, .in = "", .hundredths = 0},
    {.id = "trail-red", .label = "Red trail", .font = "bebas", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0.04f, .uppercase = false, .highlight = 0xFF4B3E, .way = Karaoke::Trail, .in = "", .hundredths = 0},
    {.id = "spot-white", .label = "Spotlight", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFFFFF, .way = Karaoke::Spotlight, .in = "", .hundredths = 0},
    {.id = "spot-yellow", .label = "Yellow spot", .font = "anton", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Spotlight, .in = "", .hundredths = 0},
    {.id = "spot-soft", .label = "Soft spot", .font = "playfair", .color = 0xFFFFFF, .outline = 0, .shadow = 0.03f, .uppercase = false, .highlight = 0xFFE9C9, .way = Karaoke::Spotlight, .in = "fade", .hundredths = 30, .italic = true},
    {.id = "spot-cyan", .label = "Cyan spot", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.04f, .uppercase = true, .highlight = 0x3CE8F0, .way = Karaoke::Spotlight, .in = "", .hundredths = 0},
    {.id = "sing-yellow", .label = "Sing along", .font = "poppins", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0, .uppercase = false, .highlight = 0xFFD21F, .way = Karaoke::Sweep, .in = "", .hundredths = 0},
    {.id = "sing-blue", .label = "Stage", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0, .uppercase = true, .highlight = 0x36C5F0, .way = Karaoke::Sweep, .in = "", .hundredths = 0, .outlineColor = 0x0B2340},
    {.id = "sing-pink", .label = "Pop song", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0, .uppercase = false, .highlight = 0xFF5C9E, .way = Karaoke::Sweep, .in = "", .hundredths = 0},
    {.id = "sing-pixel", .label = "8-bit song", .font = "pixel", .color = 0xFFFFFF, .outline = 0, .shadow = 0.09f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Sweep, .in = "", .hundredths = 0},
    {.id = "pen-yellow", .label = "Highlighter", .font = "poppins", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = false, .highlight = 0xE8B800, .way = Karaoke::Swipe, .in = "", .hundredths = 0},
    {.id = "pen-pink", .label = "Pink pen", .font = "caveat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFF4F93, .way = Karaoke::Swipe, .in = "", .hundredths = 0},
    {.id = "pen-green", .label = "Green pen", .font = "marker", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0x2FA84F, .way = Karaoke::Swipe, .in = "", .hundredths = 0},
    {.id = "tilt-loud", .label = "Tilted", .font = "bangers", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.06f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Tilt, .in = "", .hundredths = 0},
    {.id = "tilt-pink", .label = "Sassy", .font = "lobster", .color = 0xFFFFFF, .outline = 0.06f, .shadow = 0.05f, .uppercase = false, .highlight = 0xFF7AB8, .way = Karaoke::Tilt, .in = "", .hundredths = 0},
    {.id = "tilt-street", .label = "Street", .font = "marker", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0.06f, .uppercase = false, .highlight = 0xB9FF3D, .way = Karaoke::Tilt, .in = "", .hundredths = 0},
    {.id = "turn-gold", .label = "Turning", .font = "bebas", .color = 0xFFFFFF, .outline = 0.04f, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFC234, .way = Karaoke::Turn, .in = "", .hundredths = 0},
    {.id = "turn-neon", .label = "Turning neon", .font = "righteous", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0x7CF3FF, .way = Karaoke::Turn, .in = "", .hundredths = 0, .glow = 0.25f, .glowColor = 0x1AA6FF},
    {.id = "stamp-red", .label = "Stamped", .font = "anton", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0.05f, .uppercase = true, .highlight = 0xFF4B3E, .way = Karaoke::Stamp, .in = "", .hundredths = 0},
    {.id = "stamp-lime", .label = "Hit", .font = "archivo", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0, .uppercase = true, .highlight = 0xB9FF3D, .way = Karaoke::Stamp, .in = "", .hundredths = 0},
    {.id = "stamp-comic", .label = "Kapow", .font = "bangers", .color = 0xFFE14A, .outline = 0.14f, .shadow = 0.08f, .uppercase = true, .highlight = 0xFF5238, .way = Karaoke::Stamp, .in = "words-pop", .hundredths = 30, .shadowColor = 0x1A2A6E},
    {.id = "tall-white", .label = "Tall", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Stretch, .in = "", .hundredths = 0},
    {.id = "tall-blue", .label = "Taller", .font = "bebas", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = false, .highlight = 0x6CC8FF, .way = Karaoke::Stretch, .in = "", .hundredths = 0},
    {.id = "grow-lime", .label = "Loud lime", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.14f, .shadow = 0.05f, .uppercase = true, .highlight = 0xB9FF3D, .way = Karaoke::Grow, .in = "", .hundredths = 0},
    {.id = "grow-orange", .label = "Loud orange", .font = "luckiest", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.06f, .uppercase = false, .highlight = 0xFF9A2E, .way = Karaoke::Grow, .in = "", .hundredths = 0},
};

void wear(const Look& look, timeline::TextContent& text, timeline::Motion& motion) {
    timeline::TextStyle& style = text.style;
    timeline::TextStyle fresh;
    // The size and the place stay as they are.
    fresh.size = style.size;
    fresh.align = style.align;
    fresh.lineSpacing = style.lineSpacing;
    fresh.font = look.font;
    fresh.italic = look.italic;
    fresh.uppercase = look.uppercase;
    fresh.color = Color::fromHex(look.color);
    fresh.outline = look.outline;
    fresh.outlineColor = Color::fromHex(look.outlineColor);
    fresh.shadow = look.shadow;
    if (look.shadowColor != 0) fresh.shadowColor = Color::fromHex(look.shadowColor);
    fresh.glow = look.glow;
    fresh.glowColor = Color::fromHex(look.glowColor);
    fresh.highlight = Color::fromHex(look.highlight);
    style = std::move(fresh);
    text.karaoke = look.way;
    motion = {};
    motion.in = look.in;
    if (look.hundredths > 0) motion.inTime = kSecond * look.hundredths / 100;
}

// An entry holds a plain function, so each row of the table gets one of its own.
template <size_t... I>
constexpr std::array<TextPresetEntry, sizeof...(I)> entries(std::index_sequence<I...>) {
    return {{{kLooks[I].id, kLooks[I].label, [](timeline::TextContent& text, timeline::Motion& motion) { wear(kLooks[I], text, motion); }}...}};
}
constexpr auto kEntries = entries(std::make_index_sequence<std::size(kLooks)>());

}  // namespace

std::span<const TextPresetEntry> spokenLooks() { return kEntries; }

}  // namespace kortavo::render
