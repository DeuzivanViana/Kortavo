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
    float corner = -1;  // of what lies under the word, as timeline::TextStyle::markCorner
};

// One for each way: the colors, corners and sizes are for the user to change. render_test.cpp checks that no two share one.
constexpr Look kLooks[] = {
    {.id = "secret", .label = "Wait for it", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0.04f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Secret, .in = "", .hundredths = 0},
    {.id = "redacted", .label = "Top secret", .font = "mono", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = true, .highlight = 0xE0322B, .way = Karaoke::Redacted, .in = "", .hundredths = 0},
    {.id = "circled", .label = "Circled", .font = "marker", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0.04f, .uppercase = false, .highlight = 0xFF4B3E, .way = Karaoke::Circled, .in = "", .hundredths = 0},
    {.id = "squiggle", .label = "Squiggle", .font = "caveat", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0.04f, .uppercase = false, .highlight = 0xFFC234, .way = Karaoke::Squiggle, .in = "", .hundredths = 0},
    {.id = "slots", .label = "Lucky", .font = "luckiest", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.05f, .uppercase = true, .highlight = 0xFFD21F, .way = Karaoke::Slots, .in = "", .hundredths = 0, .outlineColor = 0x5A1240},
    {.id = "magnet", .label = "Magnet", .font = "archivo", .color = 0xFFFFFF, .outline = 0.06f, .shadow = 0.05f, .uppercase = true, .highlight = 0xFF5C9E, .way = Karaoke::Magnet, .in = "", .hundredths = 0},
    {.id = "shine", .label = "Polished", .font = "anton", .color = 0xD9DEE8, .outline = 0, .shadow = 0.06f, .uppercase = true, .highlight = 0xFFD84A, .way = Karaoke::Shine, .in = "", .hundredths = 0},
    {.id = "magnifier", .label = "Magnifier", .font = "poppins", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0x7CF3FF, .way = Karaoke::Magnifier, .in = "", .hundredths = 0},
    {.id = "rubber", .label = "Rubber", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0, .uppercase = false, .highlight = 0xFF8A3D, .way = Karaoke::Rubber, .in = "", .hundredths = 0, .outlineColor = 0x3A1140},
    {.id = "slide", .label = "Block slide", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFE14A, .way = Karaoke::Slide, .in = "", .hundredths = 0, .corner = 0.15f},
    {.id = "impact-hit", .label = "Impact", .font = "anton", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0.06f, .uppercase = true, .highlight = 0xFF4B3E, .way = Karaoke::Impact, .in = "", .hundredths = 0},
    {.id = "torn", .label = "Torn", .font = "archivo", .color = 0xFFFFFF, .outline = 0, .shadow = 0.04f, .uppercase = true, .highlight = 0x7CF3FF, .way = Karaoke::Glitch, .in = "", .hundredths = 0},
    {.id = "ripple", .label = "Ripple", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0, .uppercase = false, .highlight = 0x6CC8FF, .way = Karaoke::Ripple, .in = "", .hundredths = 0, .outlineColor = 0x0B2340},
    {.id = "typing", .label = "Typing", .font = "sans", .color = 0xE9FFE9, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Typing, .in = "", .hundredths = 0},
    {.id = "flip", .label = "Departures", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.06f, .uppercase = true, .highlight = 0xFFC234, .way = Karaoke::Flip, .in = "", .hundredths = 0},
    {.id = "heartbeat", .label = "Heartbeat", .font = "righteous", .color = 0xFFFFFF, .outline = 0.06f, .shadow = 0.04f, .uppercase = false, .highlight = 0xFF5C9E, .way = Karaoke::Heartbeat, .in = "", .hundredths = 0},
    {.id = "rise-fall", .label = "Rise & fall", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.06f, .uppercase = false, .highlight = 0xB9FF3D, .way = Karaoke::RiseFall, .in = "", .hundredths = 0},
    {.id = "beat", .label = "Beat", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.12f, .shadow = 0.04f, .uppercase = true, .highlight = 0xFFE14A, .way = Karaoke::Jump, .in = "", .hundredths = 0},
    {.id = "grow-lime", .label = "Loud", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.14f, .shadow = 0.05f, .uppercase = true, .highlight = 0xB9FF3D, .way = Karaoke::Grow, .in = "", .hundredths = 0},
    {.id = "trail-green", .label = "Trail", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0.04f, .uppercase = false, .highlight = 0x5CF08A, .way = Karaoke::Trail, .in = "", .hundredths = 0},
    {.id = "sing-yellow", .label = "Sing along", .font = "poppins", .color = 0xFFFFFF, .outline = 0.1f, .shadow = 0, .uppercase = false, .highlight = 0xFFD21F, .way = Karaoke::Sweep, .in = "", .hundredths = 0},
    {.id = "spot-white", .label = "Spotlight", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFFFFF, .way = Karaoke::Spotlight, .in = "", .hundredths = 0},
    {.id = "box-red", .label = "Box", .font = "oswald", .color = 0xFFFFFF, .outline = 0, .shadow = 0.04f, .uppercase = true, .highlight = 0xD8232A, .way = Karaoke::Box, .in = "", .hundredths = 0, .corner = 0},
    {.id = "box-swing", .label = "Swing box", .font = "montserrat", .color = 0xFFFFFF, .outline = 0.06f, .shadow = 0, .uppercase = true, .highlight = 0x8A56E8, .way = Karaoke::BoxTilt, .in = "", .hundredths = 0, .corner = 0.1f},
    {.id = "pill-yellow", .label = "Pill", .font = "poppins", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFE14A, .way = Karaoke::Pill, .in = "", .hundredths = 0},
    {.id = "pill-hop", .label = "Hop box", .font = "fredoka", .color = 0xFFFFFF, .outline = 0.08f, .shadow = 0, .uppercase = false, .highlight = 0xFFC234, .way = Karaoke::PillJump, .in = "", .hundredths = 0, .corner = 0.12f},
    {.id = "frame-white", .label = "Frame", .font = "montserrat", .color = 0xFFFFFF, .outline = 0, .shadow = 0.05f, .uppercase = false, .highlight = 0xFFFFFF, .way = Karaoke::Frame, .in = "", .hundredths = 0, .corner = 0},
    {.id = "line-elegant", .label = "Fine line", .font = "playfair", .color = 0xFFF6E5, .outline = 0, .shadow = 0.04f, .uppercase = false, .highlight = 0xD9A441, .way = Karaoke::Underline, .in = "fade", .hundredths = 25},
    {.id = "pen-yellow", .label = "Highlighter", .font = "poppins", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = false, .highlight = 0xE8B800, .way = Karaoke::Swipe, .in = "", .hundredths = 0, .corner = 0},
    {.id = "glow-fire", .label = "Fire", .font = "anton", .color = 0xFFF3D6, .outline = 0, .shadow = 0, .uppercase = true, .highlight = 0xFF6A1A, .way = Karaoke::Glow, .in = "", .hundredths = 0},
    {.id = "tilt-street", .label = "Street", .font = "marker", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0.06f, .uppercase = false, .highlight = 0xB9FF3D, .way = Karaoke::Tilt, .in = "", .hundredths = 0},
    {.id = "turn-neon", .label = "Turning neon", .font = "righteous", .color = 0xFFFFFF, .outline = 0, .shadow = 0, .uppercase = false, .highlight = 0x7CF3FF, .way = Karaoke::Turn, .in = "", .hundredths = 0, .glow = 0.25f, .glowColor = 0x1AA6FF},
    {.id = "stamp-comic", .label = "Kapow", .font = "bangers", .color = 0xFFE14A, .outline = 0.14f, .shadow = 0.08f, .uppercase = true, .highlight = 0xFF5238, .way = Karaoke::Stamp, .in = "words-pop", .hundredths = 30, .shadowColor = 0x1A2A6E},
    {.id = "tall-blue", .label = "Tall", .font = "bebas", .color = 0xFFFFFF, .outline = 0.05f, .shadow = 0, .uppercase = false, .highlight = 0x6CC8FF, .way = Karaoke::Stretch, .in = "", .hundredths = 0},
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
    fresh.markCorner = look.corner;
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
