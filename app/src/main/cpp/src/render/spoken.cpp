#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

using timeline::Karaoke;

constexpr float kPi = std::numbers::pi_v<float>;

void grow(const Saying& now, const Place&, Pose& p) { p.scale *= 1 + now.room * now.swell; }
void jump(const Saying& now, const Place&, Pose& p) { p.y -= 0.22f * now.swell; }
void tilt(const Saying& now, const Place& place, Pose& p) {
    p.rotation += (place.isOdd() ? 7.0f : -7.0f) * now.swell;
    p.scale *= 1 + now.room * 0.6f * now.swell;
}
void turn(const Saying& now, const Place&, Pose& p) { p.tiltY += 50 * now.swell * (1 - now.swell) * 4; }
void stampIn(const Saying& now, const Place&, Pose& p) { p.scale *= 1 + 1.6f * now.swell * (1 - now.swell); }
void stretch(const Saying& now, const Place&, Pose& p) { p.stretchY *= 1 + 0.32f * now.swell; }

// Falls from near the eye, and trembles where it hits.
void impact(const Saying& now, const Place&, Pose& p) {
    if (now.since < 0) return;
    constexpr float kFall = 0.09f;
    const float left = std::max(0.0f, 1 - now.since / kFall);
    p.scale *= 1 + 0.9f * left * left;
    p.opacity *= 1 - 0.7f * left;
    const float after = now.since - kFall;
    if (after < 0) return;
    const float strength = std::exp(-after * 11);
    p.x += 0.09f * strength * std::sin(after * 95);
    p.y += 0.06f * strength * std::sin(after * 71);
    p.rotation += 5 * strength * std::sin(after * 83);
}

// Torn into two colors, in jerks.
void glitch(const Saying& now, const Place& place, Pose& p) {
    if (now.swell <= 0) return;
    const int tick = static_cast<int>(now.since * 18);
    const float strength = now.swell * (place.chance(tick) > 0.35f ? 1.0f : 0.25f);
    p.split += 0.09f * strength;
    p.x += 0.1f * strength * (place.chance(tick + 7) - 0.5f);
    p.lean += 0.5f * strength * (place.chance(tick + 13) - 0.5f);
}

// Like the plates of an old departure board: over once, with the other color on the back.
void flip(const Saying& now, const Place&, Pose& p) {
    constexpr float kTime = 0.24f;
    if (now.since < 0 || now.since >= kTime) return;
    const float left = 1 - now.since / kTime;
    p.tiltX += 90 * left * left;
}

void heartbeat(const Saying& now, const Place&, Pose& p) {
    const auto beat = [&now](float begin, float strength) {
        const float part = (now.since - begin) / 0.18f;
        return part <= 0 || part >= 1 ? 0.0f : strength * std::sin(part * kPi);
    };
    p.scale *= 1 + beat(0, 0.24f) + beat(0.2f, 0.15f);
}

// Up while it is said; what was said sinks and fades.
void riseFall(const Saying& now, const Place&, Pose& p) {
    p.y -= 0.2f * now.swell;
    const float gone = std::clamp(now.over / 0.3f, 0.0f, 1.0f), eased = gone * (2 - gone);
    p.y += 0.12f * eased;
    p.opacity *= 1 - 0.65f * eased;
}

void ripple(const Saying& now, const Place& inWord, Pose& p) {
    const float part = (now.since - 0.035f * static_cast<float>(inWord.number)) / 0.26f;
    if (part > 0 && part < 1) p.y -= 0.26f * std::sin(part * kPi);
}

// Too blurred to be read until it is said.
void secret(const Saying& now, const Place&, Pose& p) {
    const float left = now.since < 0 ? 1.0f : std::max(0.0f, 1 - now.since / 0.2f);
    p.blur = std::max(p.blur, 0.75f * left);
    p.opacity *= 1 - 0.35f * left;
    p.scale *= 1 + 0.5f * left * (1 - left);
}

void rubber(const Saying& now, const Place&, Pose& p) {
    if (now.since < 0) return;
    const float pull = std::exp(-now.since * 6) * std::sin(now.since * 24);
    p.stretchX *= 1 + 1.5f * now.room * pull;
    p.stretchY *= 1 - 0.4f * pull;
}

// Each letter turns twice like the reel of a slot machine, one after another.
void slots(const Saying& now, const Place& inWord, Pose& p) {
    const float left = 1 - (now.since - 0.04f * static_cast<float>(inWord.number)) / 0.3f;
    if (now.since < 0 || left <= 0 || left >= 1) return;
    const float turns = left * left * 2 + 0.5f;
    p.slipY += 2 * (turns - std::floor(turns)) - 1;
}

// Thrown apart, and back together.
void magnet(const Saying& now, const Place& inWord, Pose& p) {
    const float part = now.since / 0.4f;
    if (part <= 0 || part >= 1) return;
    const float strength = (1 - part) * (1 - part) * std::min(1.0f, part * 8), angle = static_cast<float>(inWord.number) * 2.4f;
    p.x += 0.4f * strength * std::cos(angle);
    p.y += 0.4f * strength * std::sin(angle);
    p.rotation += 70 * strength * std::sin(angle * 3);
}

// From 0 to 1 where something that passes over the word is, `time` seconds long.
float passing(const Saying& now, const Place& inWord, float time) {
    if (now.since <= 0 || now.since >= time) return 0;
    const float away = now.since / time * 1.6f - 0.3f - (static_cast<float>(inWord.number) + 0.5f) / static_cast<float>(std::max(inWord.of, 1));
    return std::exp(-away * away * 30);
}
void shine(const Saying& now, const Place& inWord, Pose& p) {
    const float light = passing(now, inWord, 0.5f);
    p.flash = std::max(p.flash, light);
    p.y -= 0.07f * light;
}
void magnify(const Saying& now, const Place& inWord, Pose& p) { p.scale *= 1 + 0.4f * passing(now, inWord, 0.55f); }

constexpr SpokenMark kBox{.corner = 0.24f, .hasRoom = true}, kPill{.corner = 1, .hasRoom = true};

// In the order of the enum.
constexpr SpokenEntry kSpoken[] = {
    {"off", "Off", Karaoke::None, nullptr},
    {"color", "Color", Karaoke::Color, nullptr},
    {"box", "Box", Karaoke::Box, nullptr, kBox},
    {"one-by-one", "One by one", Karaoke::OneByOne, nullptr},
    {"grow", "Grow", Karaoke::Grow, grow},
    {"underline", "Underline", Karaoke::Underline, nullptr, SpokenMark{.corner = 1, .hasLine = true}},
    {"frame", "Frame", Karaoke::Frame, nullptr, SpokenMark{.corner = 0.19f, .hasRoom = true, .hasLine = true}},
    {"glow", "Glow", Karaoke::Glow, nullptr},
    {"trail", "Trail", Karaoke::Trail, nullptr},
    {"spotlight", "Spotlight", Karaoke::Spotlight, nullptr},
    {"sweep", "Letter fill", Karaoke::Sweep, nullptr},
    {"swipe", "Highlighter", Karaoke::Swipe, nullptr, SpokenMark{.corner = 0.17f, .hasRoom = true}},
    {"pill", "Pill", Karaoke::Pill, nullptr, kPill},
    {"jump", "Jump", Karaoke::Jump, jump},
    {"tilt", "Tilt", Karaoke::Tilt, tilt},
    {"turn", "Turn", Karaoke::Turn, turn},
    {"stamp", "Stamp", Karaoke::Stamp, stampIn},
    {"stretch", "Stretch", Karaoke::Stretch, stretch},
    {"pill-jump", "Pill jump", Karaoke::PillJump, jump, kPill},
    {"box-tilt", "Box tilt", Karaoke::BoxTilt, tilt, kBox},
    {"slide", "Block slide", Karaoke::Slide, nullptr, kBox},
    {"impact", "Impact", Karaoke::Impact, impact},
    {"glitch", "Glitch", Karaoke::Glitch, glitch},
    {"ripple", "Ripple", Karaoke::Ripple, nullptr, {}, ripple},
    {"typing", "Typing", Karaoke::Typing, nullptr},
    {"flip", "Flip", Karaoke::Flip, flip},
    {"heartbeat", "Heartbeat", Karaoke::Heartbeat, heartbeat},
    {"rise-fall", "Rise & fall", Karaoke::RiseFall, riseFall},
    {"secret", "Unblur", Karaoke::Secret, secret},
    {"redacted", "Redacted", Karaoke::Redacted, nullptr, SpokenMark{.corner = 0.1f, .hasRoom = true}},
    {"circled", "Circled", Karaoke::Circled, nullptr, SpokenMark{.hasRoom = true, .hasLine = true}},
    {"squiggle", "Squiggle", Karaoke::Squiggle, nullptr, SpokenMark{.hasLine = true}},
    {"slots", "Slot machine", Karaoke::Slots, nullptr, {}, slots},
    {"magnet", "Magnet", Karaoke::Magnet, nullptr, {}, magnet},
    {"shine", "Shine", Karaoke::Shine, nullptr, {}, shine},
    {"magnifier", "Magnifier", Karaoke::Magnifier, nullptr, {}, magnify},
    {"rubber", "Rubber", Karaoke::Rubber, rubber},
};
static_assert(std::size(kSpoken) == static_cast<size_t>(Karaoke::Rubber) + 1);

}  // namespace

std::span<const SpokenEntry> spokenWays() { return kSpoken; }
const SpokenEntry* findSpokenWay(std::string_view id) { return findEntry(spokenWays(), id); }
const SpokenEntry& spokenWay(Karaoke karaoke) { return kSpoken[static_cast<size_t>(karaoke)]; }

}  // namespace kortavo::render
