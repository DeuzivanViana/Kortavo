#include <algorithm>
#include <iterator>
#include <vector>

#include "render/catalog.h"
#include "render/find_entry.h"
#include "render/spoken_looks.h"

namespace kortavo::render {
namespace {

using timeline::Karaoke;
using timeline::Motion;
using timeline::TextContent;

constexpr Color kWhite = Color::fromHex(0xFFFFFF), kInk = Color::fromHex(0x121212), kYellow = Color::fromHex(0xFFE14A), kGreen = Color::fromHex(0x5CF08A), kRed = Color::fromHex(0xFF4B3E), kNone{0, 0, 0, 0};

// The size and the text stay as they are.
void base(TextContent& t, Motion& m, std::string_view font, bool bold, Color color, float outline, float shadow) {
    timeline::TextStyle& s = t.style;
    s.font = font;
    s.bold = bold;
    s.italic = s.uppercase = false;
    s.color = color;
    s.outline = outline;
    s.outlineColor = kInk;
    s.shadow = shadow;
    s.shadowColor = timeline::TextStyle{}.shadowColor;
    s.second = s.box = kNone;
    s.glow = 0;
    s.highlight = kYellow;
    t.karaoke = Karaoke::None;
    m = {};
}

void shines(TextContent& t, float glow, Color color) {
    t.style.glow = glow;
    t.style.glowColor = color;
}

void moves(Motion& m, std::string_view in, int hundredths) {
    m.in = in;
    m.inTime = kSecond * hundredths / 100;
}

constexpr TextPresetEntry kPresets[] = {
    {"plain", "Plain", [](TextContent& t, Motion& m) { base(t, m, "sans", true, kWhite, 0.09f, 0); }},
    {"loud", "Loud", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kWhite, 0.14f, 0.05f);
         t.style.uppercase = true;
         t.karaoke = Karaoke::Grow;
     }},
    {"green", "Green word", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kWhite, 0.12f, 0.04f);
         t.style.highlight = kGreen;
         t.style.uppercase = true;
         t.karaoke = Karaoke::Color;
         m.in = "pop";
         m.inTime = kSecond / 5;
     }},
    {"word-by-word", "Word by word", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kWhite, 0.1f, 0.05f);
         t.karaoke = Karaoke::OneByOne;
         m.in = "words-pop";
     }},
    {"rise", "Rising words", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kWhite, 0, 0.07f);
         t.karaoke = Karaoke::OneByOne;
         m.in = "words-up";
     }},
    {"card", "Card", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kInk, 0, 0);
         t.style.box = kWhite;
         m.in = "slide-up";
         m.inTime = kSecond / 4;
     }},
    {"cinema", "Cinema", [](TextContent& t, Motion& m) {
         base(t, m, "serif", false, Color::fromHex(0xF3E9D2), 0, 0.05f);
         t.style.italic = true;
         m.in = m.out = "fade";
         m.inTime = m.outTime = kSecond * 3 / 10;
     }},
    {"typed", "Typed", [](TextContent& t, Motion& m) {
         base(t, m, "mono", true, kGreen, 0, 0);
         t.style.box = Color{0, 0, 0, 170};
         m.in = "type";
         m.inTime = kSecond;
     }},
    {"slam", "Slam", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kYellow, 0.14f, 0.08f);
         t.style.uppercase = t.style.italic = true;
         m.in = "words-slam";
     }},
    {"wave", "Wave", [](TextContent& t, Motion& m) {
         base(t, m, "sans", true, kWhite, 0.1f, 0);
         m.in = "letters-pop";
         m.loop = "letters-wave";
     }},
    {"scatter", "Gathering", [](TextContent& t, Motion& m) {
         base(t, m, "serif", true, kWhite, 0, 0.05f);
         m.in = m.out = "letters-gather";
         m.inTime = m.outTime = kSecond * 8 / 10;
     }},
    {"hand", "By hand", [](TextContent& t, Motion& m) {
         base(t, m, "hand", false, kWhite, 0.05f, 0.05f);
         m.in = "letters-up";
     }},
    // ------------------------------------------------------------ for short captions, a few words at a time
    {"creator", "Creator", [](TextContent& t, Motion& m) {
         base(t, m, "montserrat", true, kWhite, 0.12f, 0.05f);
         t.style.uppercase = true;
         t.karaoke = Karaoke::Color;
         moves(m, "words-pop", 40);
     }},
    {"impact", "Impact", [](TextContent& t, Motion& m) {
         base(t, m, "anton", true, kWhite, 0.08f, 0.06f);
         t.style.uppercase = true;
         t.style.highlight = kRed;
         t.karaoke = Karaoke::Color;
         moves(m, "words-slam", 35);
     }},
    {"podcast", "Podcast", [](TextContent& t, Motion& m) {
         base(t, m, "poppins", true, kWhite, 0, 0.05f);
         t.style.highlight = kGreen;
         t.karaoke = Karaoke::OneByOne;
         m.in = "words-focus";
     }},
    {"news", "Headline", [](TextContent& t, Motion& m) {
         base(t, m, "oswald", true, kWhite, 0, 0);
         t.style.uppercase = true;
         t.style.box = Color::fromHex(0xC8102E);
         moves(m, "words-unveil", 45);
     }},
    {"trailer", "Trailer", [](TextContent& t, Motion& m) {
         base(t, m, "bebas", true, Color::fromHex(0xFFFFFF), 0, 0.03f);
         t.style.second = Color::fromHex(0x8C9AAE);
         moves(m, "letters-spacing", 60);
     }},
    {"gold", "Gold", [](TextContent& t, Motion& m) {
         base(t, m, "playfair", true, Color::fromHex(0xFFF1B8), 0.02f, 0.04f);
         t.style.second = Color::fromHex(0xC98A1B);
         moves(m, "letters-unveil", 60);
     }},
    {"sunset", "Sunset", [](TextContent& t, Motion& m) {
         base(t, m, "righteous", true, Color::fromHex(0xFFD95A), 0.06f, 0);
         t.style.second = Color::fromHex(0xFF3D81);
         moves(m, "letters-jelly", 60);
     }},
    {"neon", "Neon", [](TextContent& t, Motion& m) {
         base(t, m, "monoton", true, Color::fromHex(0xFFF0FB), 0, 0);
         shines(t, 0.35f, Color::fromHex(0xFF2FB9));
         moves(m, "letters-neon", 80);
     }},
    {"laser", "Laser", [](TextContent& t, Motion& m) {
         base(t, m, "orbitron", true, Color::fromHex(0xE8FDFF), 0, 0);
         shines(t, 0.3f, Color::fromHex(0x12C8FF));
         t.style.highlight = Color::fromHex(0x7CF3FF);
         t.karaoke = Karaoke::Color;
         moves(m, "letters-flash", 50);
     }},
    {"halo", "Halo", [](TextContent& t, Motion& m) {
         base(t, m, "fredoka", true, kWhite, 0, 0);
         shines(t, 0.28f, Color::fromHex(0xFFE9A8));
         t.karaoke = Karaoke::OneByOne;
         m.in = "words-smoke";
     }},
    {"arcade", "Arcade", [](TextContent& t, Motion& m) {
         base(t, m, "pixel", true, kYellow, 0, 0.09f);
         t.style.shadowColor = Color::fromHex(0xD62598);
         moves(m, "letters-pixels", 50);
     }},
    {"comic", "Comic", [](TextContent& t, Motion& m) {
         base(t, m, "bangers", true, kYellow, 0.12f, 0.08f);
         t.style.shadowColor = Color::fromHex(0xE0322B);
         moves(m, "words-stamp", 40);
     }},
    {"cartoon", "Cartoon", [](TextContent& t, Motion& m) {
         base(t, m, "luckiest", true, kWhite, 0.12f, 0.06f);
         t.style.second = Color::fromHex(0x7FD8FF);
         moves(m, "letters-drop", 70);
     }},
    {"blocks", "Blocks", [](TextContent& t, Motion& m) {
         base(t, m, "bungee", true, kWhite, 0, 0.07f);
         t.style.shadowColor = Color::fromHex(0x2F7FF0);
         moves(m, "letters-tall", 50);
     }},
    {"bold-pop", "Bubble gum", [](TextContent& t, Motion& m) {
         base(t, m, "fredoka", true, Color::fromHex(0xFF7AB8), 0.1f, 0);
         t.style.outlineColor = kWhite;
         moves(m, "letters-popcorn", 60);
     }},
    {"signature", "Signature", [](TextContent& t, Motion& m) {
         base(t, m, "pacifico", true, kWhite, 0, 0.05f);
         moves(m, "reveal", 70);
     }},
    {"vintage", "Vintage", [](TextContent& t, Motion& m) {
         base(t, m, "lobster", true, Color::fromHex(0xFFF3DC), 0, 0.06f);
         t.style.shadowColor = Color::fromHex(0xB5482A);
         moves(m, "words-swing", 60);
     }},
    {"notes", "Notes", [](TextContent& t, Motion& m) {
         base(t, m, "caveat", true, kInk, 0, 0);
         t.style.box = Color::fromHex(0xFFE98A);
         moves(m, "letters-fade", 60);
     }},
    {"graffiti", "Graffiti", [](TextContent& t, Motion& m) {
         base(t, m, "marker", true, Color::fromHex(0xB9FF3D), 0.05f, 0.05f);
         moves(m, "words-lean", 45);
     }},
    {"magazine", "Magazine", [](TextContent& t, Motion& m) {
         base(t, m, "abril", true, kWhite, 0, 0.03f);
         moves(m, "words-unveil", 55);
     }},
    {"glitch", "Glitch", [](TextContent& t, Motion& m) {
         base(t, m, "archivo", true, kWhite, 0, 0.04f);
         t.style.shadowColor = Color::fromHex(0x00E5FF);
         t.style.uppercase = true;
         moves(m, "words-glitch", 45);
     }},
    {"hacker", "Hacker", [](TextContent& t, Motion& m) {
         base(t, m, "mono", true, kGreen, 0, 0);
         shines(t, 0.2f, kGreen);
         moves(m, "decode", 70);
     }},
    // ------------------------------------------------------------ titles that catch the eye
    {"downpour", "Downpour", [](TextContent& t, Motion& m) {
         base(t, m, "bebas", true, kWhite, 0, 0.05f);
         t.style.second = Color::fromHex(0x6CC8FF);
         moves(m, "letters-rain", 90);
     }},
    {"warp", "Warp", [](TextContent& t, Motion& m) {
         base(t, m, "orbitron", true, kWhite, 0, 0);
         t.style.uppercase = true;
         shines(t, 0.25f, Color::fromHex(0x8A56E8));
         moves(m, "letters-through", 80);
     }},
    {"whirl", "Whirl", [](TextContent& t, Motion& m) {
         base(t, m, "righteous", true, Color::fromHex(0xFFE9A8), 0.05f, 0.05f);
         t.style.second = Color::fromHex(0xFF8A3D);
         moves(m, "letters-spiral", 90);
     }},
    {"dominoes", "Dominoes", [](TextContent& t, Motion& m) {
         base(t, m, "archivo", true, kWhite, 0, 0.07f);
         t.style.uppercase = true;
         t.style.shadowColor = Color::fromHex(0xE0322B);
         moves(m, "words-tumble", 70);
     }},
    {"curtain", "Curtain", [](TextContent& t, Motion& m) {
         base(t, m, "abril", true, Color::fromHex(0xFFF3DC), 0, 0.04f);
         m.out = "words-door";
         moves(m, "words-door", 70);
     }},
    {"fizz", "Fizz", [](TextContent& t, Motion& m) {
         base(t, m, "fredoka", true, kWhite, 0.1f, 0);
         t.style.outlineColor = Color::fromHex(0x2F7FF0);
         moves(m, "letters-bubbles", 90);
     }},
    {"burst", "Burst", [](TextContent& t, Motion& m) {
         base(t, m, "luckiest", true, kYellow, 0.12f, 0.07f);
         t.style.shadowColor = Color::fromHex(0x8A56E8);
         moves(m, "words-burst", 50);
     }},
    {"deep", "Deep", [](TextContent& t, Motion& m) {
         base(t, m, "anton", true, kWhite, 0, 0.06f);
         t.style.uppercase = true;
         m.loop = "words-beat";
         moves(m, "letters-depth", 80);
     }},
    {"jackpot", "Jackpot", [](TextContent& t, Motion& m) {
         base(t, m, "luckiest", true, Color::fromHex(0xFFE14A), 0.12f, 0.07f);
         t.style.second = Color::fromHex(0xFF8A1F);
         t.style.outlineColor = Color::fromHex(0x6B0F2B);
         moves(m, "letters-reels", 110);
     }},
    {"hyperspace", "Hyperspace", [](TextContent& t, Motion& m) {
         base(t, m, "orbitron", true, kWhite, 0, 0);
         t.style.italic = t.style.uppercase = true;
         shines(t, 0.22f, Color::fromHex(0x3D7BFF));
         moves(m, "words-light-speed", 60);
     }},
    {"old-screen", "Old screen", [](TextContent& t, Motion& m) {
         base(t, m, "pixel", true, Color::fromHex(0xD8FFE4), 0, 0);
         shines(t, 0.25f, Color::fromHex(0x2BE07A));
         t.style.highlight = kWhite;
         m.out = "words-screen-on";
         m.loop = "words-interference";
         moves(m, "words-screen-on", 70);
     }},
    {"three-hits", "Three hits", [](TextContent& t, Motion& m) {
         base(t, m, "anton", true, kWhite, 0.05f, 0.08f);
         t.style.uppercase = true;
         t.style.shadowColor = t.style.highlight = kRed;
         moves(m, "words-three-hits", 80);
     }},
    {"timber", "Timber", [](TextContent& t, Motion& m) {
         base(t, m, "bungee", true, Color::fromHex(0xFFF3DC), 0, 0.08f);
         t.style.shadowColor = Color::fromHex(0xB5482A);
         moves(m, "letters-topple", 90);
     }},
    {"treasure", "Treasure", [](TextContent& t, Motion& m) {
         base(t, m, "abril", true, Color::fromHex(0xF2C24E), 0.03f, 0.05f);
         t.style.second = Color::fromHex(0xA8691A);
         t.style.highlight = Color::fromHex(0xFFF9DC);
         m.loop = "letters-shine";
         moves(m, "letters-coin", 100);
     }},
    {"catapult", "Catapult", [](TextContent& t, Motion& m) {
         base(t, m, "bangers", true, kWhite, 0.12f, 0.08f);
         t.style.shadowColor = Color::fromHex(0x2F7FF0);
         moves(m, "words-slingshot", 90);
     }},
    {"playground", "Playground", [](TextContent& t, Motion& m) {
         base(t, m, "fredoka", true, Color::fromHex(0x7CF3FF), 0.12f, 0);
         t.style.outlineColor = Color::fromHex(0x3A1A7A);
         m.loop = "words-rock";
         moves(m, "words-jelly", 50);
     }},
};

}  // namespace

std::span<const TextPresetEntry> textPresets() {
    static const std::vector<TextPresetEntry> all = [] {
        std::vector<TextPresetEntry> both(std::begin(kPresets), std::end(kPresets));
        both.insert(both.end(), spokenLooks().begin(), spokenLooks().end());
        return both;
    }();
    return all;
}
bool isSpokenLook(const TextPresetEntry& entry) {
    return std::any_of(spokenLooks().begin(), spokenLooks().end(), [&](const TextPresetEntry& look) { return look.id == entry.id; });
}
const TextPresetEntry* findTextPreset(std::string_view id) { return findEntry(textPresets(), id); }

}  // namespace kortavo::render
