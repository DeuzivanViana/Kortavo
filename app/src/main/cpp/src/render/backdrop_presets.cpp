#include <algorithm>
#include <cmath>
#include <random>

#include "render/catalog.h"
#include "render/find_entry.h"
#include "render/frame_plan.h"

namespace kortavo::render {
namespace {

using timeline::BackdropContent;

constexpr PaletteEntry palette(std::string_view id, std::string_view label, uint32_t first, uint32_t second, uint32_t third) {
    return {id, label, Color::fromHex(first), Color::fromHex(second), Color::fromHex(third)};
}

constexpr PaletteEntry kPalettes[] = {
    palette("ice", "Ice", 0x070B14, 0x5B7FA6, 0xE6F4FF),       palette("neon", "Neon", 0x0B0618, 0x7A2BFF, 0x19F0E0),
    palette("sunset", "Sunset", 0x1A0B2E, 0xFF4F79, 0xFFC15E), palette("matrix", "Matrix", 0x020A06, 0x14A35C, 0xB8FFCB),
    palette("gold", "Gold", 0x0D0A06, 0xB98A3E, 0xFFE9B0),     palette("mono", "Mono", 0x0A0A0B, 0x8A8D93, 0xFFFFFF),
    palette("paper", "Paper", 0xF3EFE6, 0x3A3A3C, 0xE4572E),   palette("blueprint", "Blueprint", 0x0B2A5B, 0x6FA3E8, 0xF2F8FF),
    palette("ocean", "Ocean", 0x021B2B, 0x0E7C9B, 0x9BF6E3),   palette("blood", "Blood", 0x0C0304, 0xB3121D, 0xFF8A70),
    palette("rose", "Rose", 0xFFF1F0, 0xF29CA3, 0xB5445B),     palette("forest", "Forest", 0x0A140D, 0x4E7F4A, 0xE3D9A0),
    palette("candy", "Candy", 0x2A0F45, 0xFF5FB8, 0x7DE2FF),   palette("ember", "Ember", 0x0E0503, 0xD9480F, 0xFFD166),
    palette("lilac", "Lilac", 0xEFEAFB, 0x8E7CC3, 0x3D2C6B),   palette("mint", "Mint", 0xEAF7F1, 0x57B894, 0x14532D),
    palette("retro", "Retro", 0x14062B, 0xF72585, 0xFFB703),   palette("copper", "Copper", 0x10100F, 0xA65A38, 0xF0C9A8),
    palette("arctic", "Arctic", 0xE9F1F7, 0x6C8EAD, 0x16324F), palette("acid", "Acid", 0x0B0D08, 0x8BD80D, 0xF4FF61),
    palette("dusk", "Dusk", 0x0F1330, 0x5661B3, 0xF7A6B8),     palette("sand", "Sand", 0xF1E6D2, 0xC79A63, 0x6B3F22),
    palette("violet", "Violet", 0x0A0713, 0x6D4AFF, 0xE7C6FF), palette("signal", "Signal", 0x101114, 0xFF5238, 0xF5F5F5),
};

constexpr float kAsIs = timeline::kNotSet;

constexpr BackdropPreset kPresets[] = {
    {.id = "fabric", .label = "Gravity", .pattern = "mesh", .palette = "ice", .warp = "gravity", .bend = 0.7f, .dials = {18, 0, 0}, .line = 0.0022f, .glow = 0.25f},
    {.id = "drifting-grid", .label = "Drift", .pattern = "mesh", .palette = "neon", .warp = "flow", .bend = 0.55f, .dials = {14, 0, 0}, .line = 0.0025f, .glow = 0.45f},
    {.id = "waving-grid", .label = "Waving grid", .pattern = "mesh", .palette = "mono", .warp = "waves", .bend = 0.45f, .dials = {16, 4, 0}, .line = 0.002f},
    {.id = "blueprint", .label = "Blueprint", .pattern = "mesh", .palette = "blueprint", .warp = "flow", .bend = 0.2f, .bendSize = 1.6f, .speed = 0.7f, .dials = {25, 5, 0}, .line = 0.0018f},
    {.id = "cloth", .label = "Cloth", .pattern = "mesh", .palette = "gold", .warp = "cloth", .bend = 0.8f, .dials = {22, 0, 0.35f}, .line = 0.0016f, .glow = 0.2f, .turn = -14},
    {.id = "graph-paper", .label = "Notebook", .pattern = "mesh", .palette = "paper", .warp = "lens", .bend = 0.8f, .dials = {20, 5, 0}, .line = 0.0018f},
    {.id = "shockwave", .label = "Shockwave", .pattern = "mesh", .palette = "blood", .warp = "pulse", .bend = 0.7f, .dials = {20, 0, 0}, .line = 0.0025f, .glow = 0.5f},
    {.id = "synthwave", .label = "Synthwave", .pattern = "horizon", .palette = "retro", .warp = "", .line = 0.003f, .glow = 0.5f},
    {.id = "warped-horizon", .label = "Horizon", .pattern = "horizon", .palette = "dusk", .warp = "waves", .bend = 0.22f, .dials = {14, 0.5f, 0.2f}, .line = 0.0025f, .glow = 0.35f},
    {.id = "wormhole", .label = "Wormhole", .pattern = "tunnel", .palette = "violet", .warp = "swirl", .bend = 0.35f, .dials = {12, 20, 1.2f}, .line = 0.003f, .glow = 0.5f},
    {.id = "vortex", .label = "Vortex", .pattern = "rings", .palette = "acid", .warp = "swirl", .bend = 0.5f, .dials = {14, 3, 0.5f}, .line = 0.004f, .glow = 0.4f},
    {.id = "sonar", .label = "Sonar", .pattern = "rings", .palette = "matrix", .warp = "breath", .bend = 0.25f, .dials = {10, 0, 0.6f}, .line = 0.003f, .glow = 0.55f},
    {.id = "topography", .label = "Topography", .pattern = "contours", .palette = "forest", .warp = "", .line = 0.0022f},
    {.id = "ink-map", .label = "Ink map", .pattern = "contours", .palette = "sand", .warp = "liquid", .bend = 0.3f, .dials = {1.2f, 24, 0.3f}, .line = 0.002f},
    {.id = "radio-star", .label = "Radio star", .pattern = "ridges", .palette = "mono", .warp = "", .dials = {34, 0.6f, 6}, .line = 0.0025f},
    {.id = "strings", .label = "Strings", .pattern = "strands", .palette = "candy", .warp = "", .dials = {18, 0.24f, 0.35f}, .line = 0.0025f, .glow = 0.5f},
    {.id = "voice", .label = "Voice", .pattern = "strands", .palette = "neon", .warp = "breath", .bend = 0.3f, .speed = 1.6f, .dials = {7, 0.3f, 0.15f}, .line = 0.004f, .glow = 0.8f},
    {.id = "network", .label = "Network", .pattern = "plexus", .palette = "ocean", .warp = "", .line = 0.002f, .glow = 0.35f},
    {.id = "honeycomb", .label = "Honeycomb", .pattern = "hexagons", .palette = "ember", .warp = "flow", .bend = 0.2f, .dials = {9, 0.6f, 0.06f}, .line = 0.0025f, .glow = 0.45f},
    {.id = "crystal", .label = "Crystal", .pattern = "triangles", .palette = "ice", .warp = "lens", .bend = 0.6f, .dials = {9, 0.6f, 0.7f}, .line = 0.0018f, .glow = 0.2f},
    {.id = "spider", .label = "Spider", .pattern = "web", .palette = "copper", .warp = "cloth", .bend = 0.35f, .line = 0.0018f, .glow = 0.2f},
    {.id = "circuits", .label = "Circuits", .pattern = "paths", .palette = "matrix", .warp = "", .dials = {8, 3, 0.55f}, .line = 0.003f, .glow = 0.4f},
    {.id = "living-dots", .label = "Dots", .pattern = "dots", .palette = "signal", .warp = "flow", .bend = 0.3f, .dials = {22, 0.7f, 0.9f}},
    {.id = "stained-glass", .label = "Glass", .pattern = "cells", .palette = "sunset", .warp = "", .dials = {5, 0.9f, 1}, .line = 0.005f, .glow = 0.2f},
    {.id = "city-lights", .label = "City lights", .pattern = "mosaic", .palette = "gold", .warp = "", .dials = {16, 0.3f, 0.25f}, .glow = 0.4f},
    {.id = "paper-waves", .label = "Paper", .pattern = "hills", .palette = "ocean", .warp = ""},
    {.id = "dunes", .label = "Dunes", .pattern = "hills", .palette = "sand", .warp = "", .speed = 0.6f, .dials = {7, 0.09f, 0.35f}},
    {.id = "pop", .label = "Pop", .pattern = "zigzag", .palette = "signal", .warp = "waves", .bend = 0.2f},
    {.id = "ribbons", .label = "Ribbons", .pattern = "truchet", .palette = "candy", .warp = "", .dials = {5, 0.55f, 0.8f}, .turn = 45},
    {.id = "mandala", .label = "Mandala", .pattern = "kaleidoscope", .palette = "sunset", .warp = "", .dials = {8, 1.4f, 0.7f}},
    {.id = "dream", .label = "Dream", .pattern = "blend", .palette = "dusk", .warp = "flow", .bend = 0.6f},
    {.id = "blush", .label = "Blush", .pattern = "blend", .palette = "rose", .warp = "liquid", .bend = 0.35f},
    {.id = "northern-lights", .label = "Aurora", .pattern = "aurora", .palette = "ocean", .warp = ""},
    {.id = "liquid-gold", .label = "Gold", .pattern = "marble", .palette = "gold", .warp = "", .dials = {1.5f, 3, 0.6f}},
    {.id = "ink", .label = "Ink", .pattern = "marble", .palette = "violet", .warp = "liquid", .bend = 0.4f},
    {.id = "lava-lamp", .label = "Lava lamp", .pattern = "lava", .palette = "ember", .warp = "", .dials = {kAsIs, 0.12f, 0.1f}},
    {.id = "pool", .label = "Pool", .pattern = "water", .palette = "ocean", .warp = ""},
    {.id = "hyperspace", .label = "Stars", .pattern = "stars", .palette = "ice", .warp = "", .dials = {0.8f, 2, 0.45f}, .glow = 0.3f},
    {.id = "night-lights", .label = "Bokeh", .pattern = "bokeh", .palette = "sunset", .warp = ""},
    {.id = "stage", .label = "Stage", .pattern = "beams", .palette = "violet", .warp = ""},
};

void apply(BackdropContent& backdrop, const PatternEntry& pattern, const std::array<float, 3>& dials) {
    for (size_t i = 0; i < dials.size(); i++) backdrop.dials[i] = dials[i] == timeline::kNotSet ? pattern.dials[i].start : dials[i];
}

// The numbers a shader can work with, whatever the file said.
float within(const timeline::Animated& value, Micros time, float from, float to) { return std::clamp(value.at(time), from, to); }

}  // namespace

std::span<const PaletteEntry> palettes() { return kPalettes; }
std::span<const BackdropPreset> backdropPresets() { return kPresets; }

void setPalette(BackdropContent& backdrop, const PaletteEntry& palette) {
    backdrop.first = palette.first;
    backdrop.second = palette.second;
    backdrop.third = palette.third;
}

void setPattern(BackdropContent& backdrop, std::string_view id) {
    const PatternEntry* pattern = findPattern(id);
    if (pattern == nullptr) return;
    backdrop.pattern = pattern->id;
    apply(backdrop, *pattern, {timeline::kNotSet, timeline::kNotSet, timeline::kNotSet});
}

BackdropContent makeBackdrop(std::string_view pattern) {
    BackdropContent backdrop;
    setPattern(backdrop, pattern);
    setPalette(backdrop, kPalettes[0]);
    return backdrop;
}

BackdropContent makeBackdrop(const BackdropPreset& preset) {
    BackdropContent backdrop = makeBackdrop(preset.pattern);
    if (const PatternEntry* pattern = findPattern(preset.pattern)) apply(backdrop, *pattern, preset.dials);
    if (const PaletteEntry* colors = findEntry(palettes(), preset.palette)) setPalette(backdrop, *colors);
    backdrop.warp = preset.warp;
    backdrop.bend = preset.bend;
    backdrop.bendSize = preset.bendSize;
    backdrop.speed = preset.speed;
    backdrop.line = preset.line;
    backdrop.glow = preset.glow;
    backdrop.zoom = preset.zoom;
    backdrop.turn = preset.turn;
    return backdrop;
}

BackdropContent surprise(uint32_t number) {
    std::mt19937 chance(number);
    // Not std::uniform_real_distribution: each library has its own.
    const auto between = [&](float from, float to) { return from + (to - from) * static_cast<float>(chance() >> 8) / static_cast<float>(1u << 24); };
    const auto oneOf = [&](const auto& entries) -> const auto& { return entries[chance() % entries.size()]; };

    // Only patterns with something to set: a plain color is no surprise.
    const PatternEntry* pattern = &oneOf(patterns());
    while (pattern->dials[0].label.empty()) pattern = &oneOf(patterns());
    BackdropContent backdrop = makeBackdrop(pattern->id);
    setPalette(backdrop, oneOf(palettes()));
    for (size_t i = 0; i < backdrop.dials.size(); i++) {
        const Dial& dial = pattern->dials[i];
        if (dial.label.empty()) continue;
        // Near where it begins, which is where it looks well.
        const float value = dial.start + (between(0, 1) < 0.5f ? (dial.from - dial.start) * between(0, 0.45f) : (dial.to - dial.start) * between(0, 0.45f));
        backdrop.dials[i] = dial.kind == DialKind::Count ? std::round(value) : value;
    }
    if (between(0, 1) < 0.75f) {
        backdrop.warp = oneOf(warps()).id;
        backdrop.bend = between(0.2f, 0.75f);
        backdrop.bendSize = std::exp2(between(-0.4f, 0.8f));
    }
    if (pattern->hasLines) backdrop.line = between(0.0016f, 0.005f);
    if (pattern->glows) backdrop.glow = between(0, 0.7f);
    if (between(0, 1) < 0.25f) backdrop.turn = std::round(between(-45, 45));
    backdrop.speed = between(0.6f, 1.4f);
    backdrop.start = fromSeconds(static_cast<double>(between(0, 60)));
    return backdrop;
}

PatternSource patternAt(const BackdropContent& backdrop, Micros time) {
    PatternSource source{backdrop.pattern, backdrop.warp, backdrop.first, backdrop.second, backdrop.third};
    if (const PatternEntry* pattern = findPattern(backdrop.pattern)) {
        for (size_t i = 0; i < source.dials.size(); i++) source.dials[i] = within(backdrop.dials[i], time, pattern->dials[i].from, pattern->dials[i].to);
    }
    source.zoom = within(backdrop.zoom, time, 0.05f, 20);
    source.turn = backdrop.turn.at(time);
    source.line = within(backdrop.line, time, 0, 0.2f);
    source.glow = within(backdrop.glow, time, 0, 1);
    source.bend = within(backdrop.bend, time, 0, 2);
    source.bendSize = within(backdrop.bendSize, time, 0.05f, 20);
    source.seconds = static_cast<float>(toSeconds(backdrop.start) + toSeconds(time) * static_cast<double>(backdrop.speed));
    return source;
}

}  // namespace kortavo::render
