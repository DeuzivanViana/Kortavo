#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

constexpr float kTurn = 2 * std::numbers::pi_v<float>;

constexpr LoopEntry kLoops[] = {
    {"pulse", "Pulse", [](float s, int, Pose& p) { p.scale *= 1 + 0.05f * std::sin(s * kTurn * 1.2f); }},
    {"swing", "Swing", [](float s, int, Pose& p) { p.rotation += 6 * std::sin(s * kTurn * 0.6f); }},
    {"float", "Float", [](float s, int, Pose& p) { p.y += 0.012f * std::sin(s * kTurn * 0.5f); p.x += 0.006f * std::cos(s * kTurn * 0.35f); }},
    {"tremble", "Tremble", [](float s, int, Pose& p) { p.x += 0.004f * std::sin(s * 71); p.y += 0.004f * std::sin(s * 97); }},
    {"turn", "Turn", [](float s, int, Pose& p) { p.rotation += std::fmod(s * 90, 360.0f); }},
    {"blink", "Blink", [](float s, int, Pose& p) { p.opacity *= std::fmod(s, 0.8f) < 0.5f ? 1.0f : 0.15f; }},
    {"zoom-in", "Slow zoom in", [](float s, int, Pose& p) { p.scale *= 1 + 0.03f * s; }},
    {"zoom-out", "Slow zoom out", [](float s, int, Pose& p) { p.scale *= 1 + 0.3f * std::exp(-s * 0.15f); }},
    {"sway", "Sway in depth", [](float s, int, Pose& p) { p.tiltY += 22 * std::sin(s * kTurn * 0.35f); p.tiltX += 8 * std::cos(s * kTurn * 0.27f); }},
    {"words-beat", "Words beat", [](float s, int n, Pose& p) { p.scale *= 1 + 0.12f * std::pow(std::max(0.0f, std::sin(s * kTurn * 0.8f - static_cast<float>(n) * 0.9f)), 4.0f); }, Unit::Words},
    {"letters-wave", "Letter wave", [](float s, int n, Pose& p) { p.y += 0.16f * std::sin(s * kTurn * 0.8f - static_cast<float>(n) * 0.55f); }, Unit::Letters},
    {"letters-shiver", "Letters shiver", [](float s, int n, Pose& p) {
         const float tick = std::floor(s * 12) + static_cast<float>(n) * 7;
         p.x += 0.03f * std::sin(tick * 12.9f);
         p.y += 0.03f * std::sin(tick * 78.2f);
         p.rotation += 5 * std::sin(tick * 37.7f);
     }, Unit::Letters},
    // Light that runs over the letters, again and again.
    {"letters-shine", "Running light", [](float s, int n, Pose& p) {
         constexpr float kSpeed = 16, kEvery = 26;  // letters a second, and from one light to the next
         const float along = s * kSpeed - static_cast<float>(n), past = along - std::floor(along / kEvery) * kEvery - 4;
         const float light = std::exp(-past * past / 4);
         p.flash = std::max(p.flash, light);
         p.y -= 0.06f * light;
     }, Unit::Letters},
    // Some words lose the signal for a moment, others the next time.
    {"words-interference", "Interference", [](float s, int n, Pose& p) {
         constexpr float kEvery = 1.1f, kLasts = 0.24f;
         const int turn = static_cast<int>(s / kEvery), tick = static_cast<int>(s * 24);
         if (s - static_cast<float>(turn) * kEvery > kLasts || Place{n}.chance(turn) < 0.5f) return;
         p.split += 0.12f;
         p.x += 0.16f * (Place{n}.chance(tick) - 0.5f);
         p.lean += 0.6f * (Place{n}.chance(tick + 7) - 0.5f);
     }, Unit::Words},
    {"words-rock", "Rocking words", [](float s, int n, Pose& p) {
         const float side = std::sin(s * kTurn * 0.9f) * (n % 2 == 1 ? 1.0f : -1.0f);
         p.rotation += 6 * side;
         p.y -= 0.08f * std::fabs(side);
     }, Unit::Words},
};

}  // namespace

std::span<const LoopEntry> loops() { return kLoops; }
const LoopEntry* findLoop(std::string_view id) { return findEntry(loops(), id); }

}  // namespace kortavo::render
