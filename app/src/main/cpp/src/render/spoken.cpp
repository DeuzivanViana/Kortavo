#include <algorithm>

#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

using timeline::Karaoke;

// `swell` goes from 0 to 1 and back while the word is said; `room` is how much larger it may get.
void grow(float swell, float room, const Place&, Pose& p) { p.scale *= 1 + room * swell; }
void jump(float swell, float, const Place&, Pose& p) { p.y -= 0.22f * swell; }
void tilt(float swell, float room, const Place& place, Pose& p) {
    p.rotation += (place.isOdd() ? 7.0f : -7.0f) * swell;
    p.scale *= 1 + room * 0.6f * swell;
}
void turn(float swell, float, const Place&, Pose& p) { p.tiltY += 50 * swell * (1 - swell) * 4; }
void stampIn(float swell, float, const Place&, Pose& p) { p.scale *= 1 + 1.6f * swell * (1 - swell); }
void stretch(float swell, float, const Place&, Pose& p) { p.stretchY *= 1 + 0.32f * swell; }

// In the order of the enum.
constexpr SpokenEntry kSpoken[] = {
    {"off", "Off", Karaoke::None, nullptr},
    {"color", "Color", Karaoke::Color, nullptr},
    {"box", "Box", Karaoke::Box, nullptr},
    {"one-by-one", "One by one", Karaoke::OneByOne, nullptr},
    {"grow", "Grow", Karaoke::Grow, grow},
    {"underline", "Underline", Karaoke::Underline, nullptr},
    {"frame", "Frame", Karaoke::Frame, nullptr},
    {"glow", "Glow", Karaoke::Glow, nullptr},
    {"trail", "Trail", Karaoke::Trail, nullptr},
    {"spotlight", "Spotlight", Karaoke::Spotlight, nullptr},
    {"sweep", "Letter fill", Karaoke::Sweep, nullptr},
    {"swipe", "Highlighter", Karaoke::Swipe, nullptr},
    {"pill", "Pill", Karaoke::Pill, nullptr},
    {"jump", "Jump", Karaoke::Jump, jump},
    {"tilt", "Tilt", Karaoke::Tilt, tilt},
    {"turn", "Turn", Karaoke::Turn, turn},
    {"stamp", "Stamp", Karaoke::Stamp, stampIn},
    {"stretch", "Stretch", Karaoke::Stretch, stretch},
    {"pill-jump", "Pill jump", Karaoke::PillJump, jump},
    {"box-tilt", "Box tilt", Karaoke::BoxTilt, tilt},
};
static_assert(std::size(kSpoken) == static_cast<size_t>(Karaoke::BoxTilt) + 1);

}  // namespace

std::span<const SpokenEntry> spokenWays() { return kSpoken; }
const SpokenEntry* findSpokenWay(std::string_view id) { return findEntry(spokenWays(), id); }
const SpokenEntry& spokenWay(Karaoke karaoke) { return kSpoken[static_cast<size_t>(karaoke)]; }

}  // namespace kortavo::render
