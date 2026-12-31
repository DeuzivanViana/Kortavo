#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

constexpr float kTurn = 2 * std::numbers::pi_v<float>;

// ---------------------------------------------------------------- ways to get there, from 1 to 0

// Fast first, then settling.
float settle(float away) { return away * away * away; }
// Goes past its aim and comes back.
float overshoot(float away) { return away * away * (2.7f * away - 1.7f); }
// Swings around its aim, less and less.
float spring(float away) { return away * away * std::cos((1 - away) * kTurn * 2); }
// Falls and jumps, less and less.
float bounce(float away) { return std::fabs(std::cos((1 - away) * 2.5f * kTurn / 2)) * away * away; }
// On and off, on more and more.
bool flickers(float away, const Place& place) { return away > 0 && std::sin((1 - away) * (1 - away) * 40 + place.chance() * kTurn) < away * 2 - 1; }
float sideOf(const Place& place) { return place.isOdd() ? 1.0f : -1.0f; }

// ---------------------------------------------------------------- movements that several entries share

using Pass = const Place&;

void fade(float away, Pose& p) { p.opacity *= 1 - away; }
// There early, so that the movement itself is seen.
void appear(float away, Pose& p) { p.opacity *= 1 - settle(away); }

void onlyFade(float a, Pass, Pose& p) { fade(a, p); }
void pop(float a, Pass, Pose& p) { p.scale *= std::max(0.0f, 1 - overshoot(a)); appear(a, p); }
void elastic(float a, Pass, Pose& p) { p.scale *= std::max(0.0f, 1 - spring(a)); }
void shrink(float a, Pass, Pose& p) { p.scale *= 1 + settle(a) * 2.2f; fade(a, p); }
void through(float a, Pass, Pose& p) { p.scale *= 1 + settle(a) * 5; p.blur = std::max(p.blur, a * 0.7f); fade(a, p); }
void focus(float a, Pass, Pose& p) { p.blur = std::max(p.blur, a); p.scale *= 1 + 0.3f * a; fade(a, p); }

void rise(float a, Pass, Pose& p) { p.y += settle(a) * 0.9f; fade(a, p); }
void sink(float a, Pass, Pose& p) { p.y -= settle(a) * 0.9f; fade(a, p); }
void fromLeft(float a, Pass, Pose& p) { p.x -= settle(a) * 1.4f; fade(a, p); }
void fromRight(float a, Pass, Pose& p) { p.x += settle(a) * 1.4f; fade(a, p); }
void drop(float a, Pass, Pose& p) { p.y -= bounce(a) * 1.4f; appear(a, p); }
void zigzag(float a, Pass place, Pose& p) { p.y += sideOf(place) * settle(a) * 1.1f; fade(a, p); }

// Out of a line that nobody sees, as in title sequences.
void unveilUp(float a, Pass, Pose& p) { p.slipY += settle(a); }
void unveilDown(float a, Pass, Pose& p) { p.slipY -= settle(a); }
void unveilSide(float a, Pass, Pose& p) { p.slipX -= settle(a); }
void wipe(float a, Pass, Pose& p) { p.shown = 1 - a * a; }

void flip(float a, Pass, Pose& p) { p.tiltX += settle(a) * 88; fade(a * a, p); }
void door(float a, Pass, Pose& p) { p.tiltY += settle(a) * 88; fade(a * a, p); }
void turn(float a, Pass, Pose& p) { p.rotation -= settle(a) * 120; p.scale *= 1 - 0.6f * settle(a); fade(a, p); }
void swing(float a, Pass, Pose& p) { p.rotation += 50 * spring(a); appear(a, p); }
void roll(float a, Pass, Pose& p) { p.x -= settle(a) * 1.4f; p.rotation -= settle(a) * 360; fade(a, p); }
void tumble(float a, Pass place, Pose& p) { p.y -= settle(a) * 1.3f; p.rotation += sideOf(place) * settle(a) * 70; appear(a, p); }
void lean(float a, Pass, Pose& p) { p.x -= settle(a) * 1.2f; p.lean += spring(a) * 0.9f; fade(a, p); }

void jelly(float a, Pass, Pose& p) { p.stretchX *= 1 + 0.6f * spring(a); p.stretchY *= 1 - 0.6f * spring(a); appear(a, p); }
void widen(float a, Pass, Pose& p) { p.stretchX *= std::max(0.0f, 1 - overshoot(a)); }
void grow(float a, Pass, Pose& p) { p.stretchY *= std::max(0.0f, 1 - overshoot(a)); }
void squash(float a, Pass, Pose& p) { p.y -= settle(a) * 1.4f; p.stretchY *= 1 + settle(a) * 1.5f; p.stretchX *= 1 - 0.5f * settle(a); fade(a, p); }

void spiral(float a, Pass place, Pose& p) {
    const float way = settle(a) * 1.4f, angle = way * 4 + place.chance() * kTurn;
    p.x += std::cos(angle) * way;
    p.y += std::sin(angle) * way;
    p.scale *= 1 - 0.8f * settle(a);
    fade(a, p);
}
void glitch(float a, Pass place, Pose& p) {
    // Jumps from place to place, as if the signal were lost.
    const float tick = std::floor(a * 9), strong = std::ceil(a) * a;
    p.x += (Place{static_cast<int>(tick) + place.number * 11}.chance(1) - 0.5f) * strong * 0.9f;
    p.stretchX *= 1 + (Place{static_cast<int>(tick) + place.number * 5}.chance(2) - 0.5f) * strong;
    p.split += strong * 0.22f;
    if (a > 0.85f) p.opacity = 0;
}
void ghost(float a, Pass, Pose& p) { p.split += settle(a) * 0.7f; fade(a, p); }
void flash(float a, Pass, Pose& p) { p.flash = std::sqrt(a); p.scale *= 1 + 0.25f * settle(a); if (a >= 1) p.opacity = 0; }
void neon(float a, Pass place, Pose& p) { if (a >= 1 || flickers(a, place)) p.opacity *= 0.08f; p.flash = a * 0.8f; }
void squares(float a, Pass, Pose& p) { p.blocks = a; fade(a * a, p); }
void grains(float a, Pass, Pose& p) { p.dissolved = a; }
void smoke(float a, Pass place, Pose& p) { p.y += a * a * 0.6f; p.x += std::sin(a * 5 + place.chance() * kTurn) * a * 0.25f; p.blur = std::max(p.blur, a); fade(a, p); }
// Reels of a slot machine: past its place again and again, slower and slower.
void reel(float a, Pass, Pose& p) { p.slipY += a >= 1 ? 1.0f : 2 * (a * a * 3 + 0.5f - std::floor(a * a * 3 + 0.5f)) - 1; }
// A streak of light that brakes.
void streak(float a, Pass, Pose& p) {
    p.x += settle(a) * 2.2f;
    p.stretchX *= 1 + 3 * settle(a);
    p.split += settle(a) * 0.3f;
    fade(a, p);
}
// An old screen: a bright line first, which opens.
void screenOn(float a, Pass, Pose& p) {
    constexpr float kLine = 0.06f, kOpens = 0.5f;
    const float closed = std::min(a / kOpens, 1.0f);
    p.stretchX *= std::min((1 - a) / (1 - kOpens), 1.0f);
    p.stretchY *= 1 - (1 - kLine) * settle(closed);
    p.flash = closed;
}
// Closer to its place at each of three hits, with nothing between them.
void threeHits(float a, Pass place, Pose& p) {
    if (a >= 1) p.opacity = 0;
    const float left = std::ceil(a * 3) / 3;
    p.scale *= 1 + left * left * 2;
    p.rotation += sideOf(place) * left * 12;
    p.flash = left > 0 ? std::max(0.0f, a * 3 - std::floor(a * 3)) * 0.8f : 0.0f;
}
void topple(float a, Pass, Pose& p) { p.rotation -= 95 * bounce(a); appear(a, p); }
void coin(float a, Pass, Pose& p) { p.tiltY += settle(a) * 900; p.y -= std::sin(a * kTurn / 2) * 0.5f; appear(a, p); }
// Pulled back slowly, then let go.
void slingshot(float a, Pass, Pose& p) {
    constexpr float kLetGo = 0.45f, kPull = 0.5f;
    const float pulled = (1 - a) / (1 - kLetGo), left = a / kLetGo;
    const float strength = a > kLetGo ? pulled : left * left * std::cos((1 - left) * kTurn);
    p.x -= kPull * strength;
    p.stretchX *= 1 + 0.45f * strength;
    p.lean += 0.3f * strength;
    p.opacity *= std::min(1.0f, pulled * 3);
}
void cut(float a, Pass, Pose& p) { if (a > 0) p.opacity = 0; }

constexpr EntranceEntry kEntrances[] = {
    // ------------------------------------------------------------ of any clip
    {"fade", "Fade", onlyFade},
    {"slide-up", "Slide up", [](float a, Pass, Pose& p) { p.y += settle(a) * 0.35f; fade(a, p); }},
    {"slide-down", "Slide down", [](float a, Pass, Pose& p) { p.y -= settle(a) * 0.35f; fade(a, p); }},
    {"slide-left", "Slide left", [](float a, Pass, Pose& p) { p.x += settle(a) * 0.45f; fade(a, p); }},
    {"slide-right", "Slide right", [](float a, Pass, Pose& p) { p.x -= settle(a) * 0.45f; fade(a, p); }},
    {"grow", "Grow", [](float a, Pass, Pose& p) { p.scale *= 1 - settle(a); fade(a * a, p); }},
    {"shrink", "Shrink", [](float a, Pass, Pose& p) { p.scale *= 1 + settle(a) * 1.4f; fade(a, p); }},
    {"pop", "Pop", pop},
    {"elastic", "Elastic", elastic},
    {"bounce", "Bounce", [](float a, Pass, Pose& p) { p.y -= bounce(a) * 0.5f; fade(a * a * a * a, p); }},
    {"spin", "Spin", [](float a, Pass, Pose& p) { p.rotation -= settle(a) * 270; p.scale *= 1 - 0.7f * settle(a); fade(a, p); }},
    {"focus", "Focus", [](float a, Pass, Pose& p) { p.blur = a; fade(a * a, p); }},
    {"reveal", "Reveal", wipe},
    {"flip", "Flip", [](float a, Pass, Pose& p) { p.tiltY += settle(a) * 88; appear(a, p); }},
    {"fold", "Fold", [](float a, Pass, Pose& p) { p.tiltX -= settle(a) * 85; p.y += settle(a) * 0.08f; fade(a * a, p); }},
    {"hinge", "Hinge", [](float a, Pass, Pose& p) { p.rotation += 40 * a * a * std::cos((1 - a) * kTurn * 1.5f); appear(a, p); }},
    {"fly", "Fly in", [](float a, Pass, Pose& p) { p.scale *= 1 + settle(a) * 4; p.tiltX += settle(a) * 50; p.blur = std::max(p.blur, a * 0.6f); fade(a, p); }},
    {"type", "Typewriter", [](float a, Pass, Pose& p) { p.letters = 1 - a; }, Unit::Whole, true},
    {"decode", "Decode", [](float a, Pass, Pose& p) { p.scrambled = a; fade(a * a * a * a, p); }, Unit::Whole, true},

    // ------------------------------------------------------------ word by word
    {"words-fade", "Fade", onlyFade, Unit::Words, true},
    {"words-cut", "Cut in", cut, Unit::Words, true},
    {"words-up", "Rise", rise, Unit::Words, true},
    {"words-down", "Sink", sink, Unit::Words, true},
    {"words-left", "From left", fromLeft, Unit::Words, true, Order::Backward},
    {"words-right", "From right", fromRight, Unit::Words, true},
    {"words-sides", "Two sides", [](float a, Pass place, Pose& p) { p.x += sideOf(place) * settle(a) * 1.5f; fade(a, p); }, Unit::Words, true},
    {"words-zigzag", "Zigzag", zigzag, Unit::Words, true},
    {"words-unveil", "Unveil", unveilUp, Unit::Words, true},
    {"words-lower", "Lower", unveilDown, Unit::Words, true},
    {"words-emerge", "Emerge", unveilSide, Unit::Words, true},
    {"words-wipe", "Wipe", wipe, Unit::Words, true},
    {"words-pop", "Pop", pop, Unit::Words, true},
    {"words-burst", "Burst", pop, Unit::Words, true, Order::FromMiddle},
    {"words-elastic", "Elastic", elastic, Unit::Words, true},
    {"words-jelly", "Jelly", jelly, Unit::Words, true},
    {"words-widen", "Widen", widen, Unit::Words, true},
    {"words-squash", "Squash", squash, Unit::Words, true},
    {"words-slam", "Slam", shrink, Unit::Words, true},
    {"words-stamp", "Stamp", [](float a, Pass place, Pose& p) { p.scale *= 1 + settle(a) * 1.8f; p.rotation += sideOf(place) * (settle(a) * 25 + 9 * spring(a)); fade(a * a, p); }, Unit::Words, true},
    {"words-through", "Fly through", through, Unit::Words, true},
    {"words-focus", "Focus", focus, Unit::Words, true},
    {"words-smoke", "Smoke", smoke, Unit::Words, true, Order::Mixed},
    {"words-flip", "Flip", flip, Unit::Words, true},
    {"words-door", "Door", door, Unit::Words, true},
    {"words-swing", "Swing", swing, Unit::Words, true},
    {"words-tumble", "Tumble", tumble, Unit::Words, true},
    {"words-spiral", "Spiral", spiral, Unit::Words, true},
    {"words-lean", "Brake", lean, Unit::Words, true},
    {"words-drop", "Drop", drop, Unit::Words, true},
    {"words-glitch", "Glitch", glitch, Unit::Words, true, Order::Together},
    {"words-ghost", "Ghost", ghost, Unit::Words, true},
    {"words-flash", "Flash", flash, Unit::Words, true},
    {"words-pixels", "Pixels", squares, Unit::Words, true},
    {"words-dissolve", "Dissolve", grains, Unit::Words, true},
    {"words-slingshot", "Slingshot", slingshot, Unit::Words, true},
    {"words-light-speed", "Light speed", streak, Unit::Words, true},
    {"words-screen-on", "Screen on", screenOn, Unit::Words, true},
    {"words-three-hits", "Three hits", threeHits, Unit::Words, true},

    // ------------------------------------------------------------ letter by letter
    {"letters-fade", "Fade", onlyFade, Unit::Letters, true},
    {"letters-twinkle", "Twinkle", onlyFade, Unit::Letters, true, Order::Mixed},
    {"letters-up", "Rise", rise, Unit::Letters, true},
    {"letters-down", "Sink", sink, Unit::Letters, true},
    {"letters-left", "From left", fromLeft, Unit::Letters, true, Order::Backward},
    {"letters-right", "From right", fromRight, Unit::Letters, true},
    {"letters-zigzag", "Zigzag", zigzag, Unit::Letters, true},
    {"letters-unveil", "Unveil", unveilUp, Unit::Letters, true},
    {"letters-lower", "Lower", unveilDown, Unit::Letters, true, Order::FromMiddle},
    {"letters-pop", "Pop", pop, Unit::Letters, true},
    {"letters-popcorn", "Popcorn", [](float a, Pass place, Pose& p) { pop(a, place, p); p.y -= std::sin(a * kTurn / 2) * 0.5f; }, Unit::Letters, true, Order::Mixed},
    {"letters-middle", "From the middle", pop, Unit::Letters, true, Order::FromMiddle},
    {"letters-elastic", "Elastic", elastic, Unit::Letters, true},
    {"letters-jelly", "Jelly", jelly, Unit::Letters, true},
    {"letters-tall", "Grow tall", grow, Unit::Letters, true},
    {"letters-wide", "Widen", widen, Unit::Letters, true, Order::FromEnds},
    {"letters-drop", "Drop", drop, Unit::Letters, true},
    {"letters-rain", "Rain", squash, Unit::Letters, true, Order::Mixed},
    {"letters-slam", "Slam", shrink, Unit::Letters, true},
    {"letters-through", "Fly through", through, Unit::Letters, true, Order::Mixed},
    {"letters-focus", "Focus", focus, Unit::Letters, true},
    {"letters-smoke", "Smoke", smoke, Unit::Letters, true},
    {"letters-flip", "Flip", flip, Unit::Letters, true},
    {"letters-door", "Door", door, Unit::Letters, true},
    {"letters-turn", "Turn", turn, Unit::Letters, true},
    {"letters-roll", "Roll in", roll, Unit::Letters, true, Order::Backward},
    {"letters-swing", "Swing", swing, Unit::Letters, true},
    {"letters-tumble", "Tumble", tumble, Unit::Letters, true},
    {"letters-spiral", "Spiral", spiral, Unit::Letters, true},
    {"letters-lean", "Brake", lean, Unit::Letters, true, Order::Backward},
    {"letters-wave", "Wave in", [](float a, Pass, Pose& p) { p.y += std::sin(a * kTurn) * a * 0.9f; fade(a, p); }, Unit::Letters, true},
    {"letters-bubbles", "Bubbles",
     [](float a, Pass place, Pose& p) {
         p.y += a * 1.3f;
         p.x += std::sin(a * 9 + place.chance() * kTurn) * a * 0.3f;
         p.scale *= 1 - 0.6f * a;
         fade(a, p);
     }, Unit::Letters, true, Order::Mixed},
    {"letters-spacing", "Tracking", [](float a, Pass place, Pose& p) { p.x += place.side() * settle(a) * 1.5f; p.blur = std::max(p.blur, a * 0.3f); fade(a, p); }, Unit::Letters, true, Order::Together},
    {"letters-spread", "Spread out", [](float a, Pass place, Pose& p) { p.x -= place.side() * settle(a) * 1.4f; fade(a, p); }, Unit::Letters, true, Order::Together},
    {"letters-gather", "Gather",
     [](float a, Pass place, Pose& p) {
         const float angle = static_cast<float>(place.number) * 2.4f;
         p.x += std::cos(angle) * settle(a) * 1.4f;
         p.y += std::sin(angle) * settle(a) * 1.4f;
         p.rotation += std::sin(angle * 3) * settle(a) * 160;
         fade(a, p);
     }, Unit::Letters, true},
    {"letters-depth", "Depth", [](float a, Pass place, Pose& p) { p.scale *= std::max(0.0f, 1 + (place.chance() * 4 - 1) * settle(a)); p.blur = std::max(p.blur, a * 0.8f); fade(a, p); }, Unit::Letters, true, Order::Together},
    {"letters-glitch", "Glitch", glitch, Unit::Letters, true, Order::Mixed},
    {"letters-ghost", "Ghost", ghost, Unit::Letters, true},
    {"letters-flash", "Flash", flash, Unit::Letters, true},
    {"letters-neon", "Neon on", neon, Unit::Letters, true, Order::Mixed},
    {"letters-pixels", "Pixels", squares, Unit::Letters, true},
    {"letters-dissolve", "Dissolve", grains, Unit::Letters, true},
    {"letters-reels", "Slot machine", reel, Unit::Letters, true},
    {"letters-topple", "Topple", topple, Unit::Letters, true},
    {"letters-coin", "Coin toss", coin, Unit::Letters, true},
};

}  // namespace

Pose together(const Pose& a, const Pose& b) {
    return {.x = a.x + b.x,
            .y = a.y + b.y,
            .scale = a.scale * b.scale,
            .rotation = a.rotation + b.rotation,
            .opacity = a.opacity * b.opacity,
            .blur = std::max(a.blur, b.blur),
            .shown = std::min(a.shown, b.shown),
            .tiltX = a.tiltX + b.tiltX,
            .tiltY = a.tiltY + b.tiltY,
            .slipX = a.slipX + b.slipX,
            .slipY = a.slipY + b.slipY,
            .stretchX = a.stretchX * b.stretchX,
            .stretchY = a.stretchY * b.stretchY,
            .lean = a.lean + b.lean,
            .flash = std::max(a.flash, b.flash),
            .split = a.split + b.split,
            .blocks = std::max(a.blocks, b.blocks),
            .dissolved = std::max(a.dissolved, b.dissolved)};
}

float Place::chance(int salt) const {
    const float wave = std::sin(static_cast<float>(number) * 12.9898f + static_cast<float>(salt) * 78.233f) * 43758.547f;
    return wave - std::floor(wave);
}

float turnOf(Order order, const Place& place) {
    const float side = place.side();
    switch (order) {
        case Order::Forward: return (side + 1) / 2;
        case Order::Backward: return (1 - side) / 2;
        case Order::FromMiddle: return std::fabs(side);
        case Order::FromEnds: return 1 - std::fabs(side);
        case Order::Mixed: return place.of <= 1 ? 0.0f : place.chance();
        case Order::Together: return 0;
    }
    return 0;
}

std::span<const EntranceEntry> entrances() { return kEntrances; }
const EntranceEntry* findEntrance(std::string_view id) { return findEntry(entrances(), id); }

}  // namespace kortavo::render
