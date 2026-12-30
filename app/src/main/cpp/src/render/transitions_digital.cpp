// Transitions that look like a broken signal.
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

using enum TransitionGroup;

constexpr TransitionEntry kEntries[] = {
    {"glitch", "Glitch", Glitch, R"(
vec4 transition(vec2 uv) {
    float strength = sin(3.14159 * progress), tick = floor(progress * 14.0);
    float row = floor(uv.y * 24.0), shift = (noise(vec2(row, tick)) - 0.5) * 0.4 * strength;
    bool next = noise(vec2(row + 5.0, tick)) < smoothstep(0.2, 0.8, progress);
    vec2 a = vec2(uv.x + shift, uv.y), b = vec2(uv.x + shift * 1.25 + 0.01 * strength, uv.y);
    return next ? vec4(to(b).r, to(a).gb, 1.0) : vec4(from(b).r, from(a).gb, 1.0);
})"},
    {"pixels", "Pixels", Glitch, R"(
vec4 transition(vec2 uv) {
    vec2 cells = vec2(aspect, 1.0) * mix(300.0, 14.0, sin(3.14159 * progress));
    vec2 p = (floor(uv * cells) + 0.5) / cells;
    return mix(from(p), to(p), smoothstep(0.35, 0.65, progress));
})"},
    {"spectrum", "Color rush", Glitch, R"(
vec4 transition(vec2 uv) {
    float strength = sin(3.14159 * progress) * 0.3;
    vec4 a = vec4(0.0), b = vec4(0.0);
    vec3 all = vec3(0.0);
    for (int i = 0; i < 12; i++) {
        float n = float(i) / 11.0;
        vec3 tint = clamp(vec3(1.5 - 3.0 * n, 1.5 - abs(n - 0.5) * 3.0, 3.0 * n - 1.5), 0.0, 1.0);
        all += tint;
        vec2 p = 0.5 + (uv - 0.5) * (1.0 - strength * n);
        a += from(p) * vec4(tint, 1.0);
        b += to(p) * vec4(tint, 1.0);
    }
    vec4 mixed = mix(a, b, smoothstep(0.35, 0.65, progress));
    return vec4(mixed.rgb / all, 1.0);
})"},
    {"rgb-split", "RGB split", Glitch, R"(
vec4 transition(vec2 uv) {
    float s = swell(), t = smoothstep(0.4, 0.6, progress), tick = floor(progress * 12.0), angle = noise(vec2(tick, 3.0)) * 6.28318;
    vec2 apart = vec2(cos(angle) / aspect, sin(angle)) * 0.09 * s * (0.4 + noise(vec2(tick, 8.0)));
    return vec4(both(uv + apart, t).r, both(uv, t).g, both(uv - apart, t).b, 1.0);
})"},
    {"datamosh", "Datamosh", Glitch, R"(
vec4 transition(vec2 uv) {
    // The new movement drags the old picture along, block by block.
    vec2 cell = floor(spot(uv) * 22.0), flow = vec2(cloud(cell * 0.13 + 5.0), cloud(cell * 0.13 + 60.0)) - 0.5;
    float t = progress, next = step(noise(cell) + 0.001, smoothstep(0.35, 0.95, t));
    vec3 old = from(folded(uv + flow * t * 1.3)).rgb, fresh = to(folded(uv - flow * (1.0 - t) * 0.9)).rgb;
    old += (fresh - lumaOf(fresh)) * 0.8 * swell() * smoothstep(0.1, 0.6, t);
    return vec4(clamp(mix(old, fresh, next), 0.0, 1.0), 1.0);
})"},
    {"vhs", "VHS", Glitch, R"(
vec4 transition(vec2 uv) {
    float s = smoothstep(0.0, 0.8, swell()), tick = floor(progress * 24.0), row = floor(uv.y * 240.0);
    float band = 1.0 - smoothstep(0.0, 0.14, abs(uv.y - 1.2 + progress * 1.4));
    float bend = ((noise(vec2(row, tick)) - 0.5) * (0.012 + 0.16 * band) + 0.012 * sin(uv.y * 14.0 + tick)) * s;
    vec2 p = vec2(uv.x + bend, uv.y);
    float t = smoothstep(-0.03, 0.03, uv.y - 1.2 + progress * 1.4);
    // The tape keeps colors worse than light.
    vec3 near = both(p, t).rgb, color_ = (both(p + vec2(0.012, 0.0) * s, t).rgb + both(p + vec2(0.024, 0.0) * s, t).rgb) * 0.5;
    vec3 c = mix(near, color_ - lumaOf(color_) + lumaOf(near), s);
    float snow = step(0.86 - 0.3 * band, noise(vec2(floor(uv.x * 90.0) + tick * 7.0, row))) * band;
    return vec4(clamp(c * (1.0 - 0.12 * s * mod(row, 2.0)) + snow * 0.7 * s, 0.0, 1.0), 1.0);
})"},
    {"static", "TV static", Glitch, R"(
vec4 transition(vec2 uv) {
    float tick = floor(progress * 30.0), s = smoothstep(0.5, 1.0, swell());
    float snow = noise(floor(spot(uv) * 260.0) + 500.0 + tick * 37.0) * (0.75 + 0.25 * sin(uv.y * 30.0 + tick));
    float slip = (noise(vec2(floor(uv.y * 40.0), tick)) - 0.5) * 0.1 * s;
    return vec4(mix(both(vec2(uv.x + slip, uv.y), step(0.5, progress)).rgb, vec3(snow), s), 1.0);
})"},
    {"crt", "Screen off", Glitch, R"(
vec4 transition(vec2 uv) {
    float closed = 1.0 - abs(progress * 2.0 - 1.0);
    vec2 open = vec2(1.0 - smoothstep(0.75, 1.0, closed), 1.0 - 0.985 * smoothstep(0.0, 0.75, closed));
    vec2 p = 0.5 + (uv - 0.5) / max(open, vec2(0.002)), inside = step(vec2(0.0), p) * step(p, vec2(1.0));
    vec3 c = both(p, step(0.5, progress)).rgb;
    return vec4(min(mix(c, vec3(0.85, 0.95, 1.0), smoothstep(0.35, 0.8, closed)), 1.0) * inside.x * inside.y, 1.0);
})"},
    {"blocks", "Blocks", Glitch, R"(
vec4 transition(vec2 uv) {
    float s = swell(), tick = floor(progress * 16.0);
    vec2 large = floor(uv * vec2(5.0, 9.0)), small = floor(uv * vec2(18.0, 34.0));
    float a = noise(large + tick * 13.0), b = noise(small + tick * 29.0);
    vec2 p = uv + vec2(a < s * 0.45 ? (noise(large + tick) - 0.5) * 0.35 : 0.0, b < s * 0.2 ? 0.06 : 0.0) * s;
    float next = step(0.5, progress + (noise(large + 7.0) - 0.5) * 0.7 * s);
    vec3 c = vec3(both(p + vec2(0.012 * s, 0.0), next).r, both(p, next).g, both(p - vec2(0.012 * s, 0.0), next).b);
    return vec4(b < s * 0.05 ? 1.0 - c : c, 1.0);
})"},
    {"interlace", "Interlace", Glitch, R"(
vec4 transition(vec2 uv) {
    float way = mod(floor(uv.y * 48.0), 2.0) < 0.5 ? 1.0 : -1.0, x = uv.x + way * eased(progress);
    return x >= 0.0 && x < 1.0 ? from(vec2(x, uv.y)) : to(vec2(x - way, uv.y));
})"},
    {"pixel-stretch", "Stretch", Glitch, R"(
vec4 transition(vec2 uv) {
    // From some height on, each column repeats its last pixel.
    float column = floor(uv.x * aspect * 120.0), s = smoothstep(0.0, 1.0, swell());
    float rough = cloud(vec2(column * 0.06, 2.0)) * 0.7 + noise(vec2(column, 5.0)) * 0.3, last = 1.0 - s * (0.55 + 0.6 * rough);
    return both(vec2(uv.x, min(uv.y, max(last, 0.02))), smoothstep(0.42, 0.58, progress));
})"},
    {"signal", "No signal", Glitch, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), s = swell(), y = fract(uv.y + t * 3.0);
    float x = uv.x + s * (0.06 * sin(y * 7.0 + progress * 20.0) + 0.05 * (noise(vec2(floor(y * 90.0), floor(progress * 20.0))) - 0.5));
    float bar = 1.0 - min(s * 6.0, 1.0) * (1.0 - smoothstep(0.0, 0.05, min(y, 1.0 - y)));
    vec3 c = vec3(both(vec2(x + 0.015 * s, y), step(0.5, t)).r, both(vec2(x, y), step(0.5, t)).g, both(vec2(x - 0.015 * s, y), step(0.5, t)).b);
    return vec4(c * bar, 1.0);
})"},
    {"slices", "Slices", Glitch, R"(
vec4 transition(vec2 uv) {
    float line = uv.y + (uv.x - 0.5) * 0.12, slice = floor(line * 9.0 + 0.8 * sin(line * 17.0)), chance = noise(vec2(slice + 20.0, 4.0));
    float t = eased(clamp(progress * 1.6 - chance * 0.6, 0.0, 1.0)), way = noise(vec2(slice + 20.0, 9.0)) < 0.5 ? 1.0 : -1.0;
    vec3 c;
    for (int i = 0; i < 3; i++) {
        float x = uv.x + way * t + (float(i) - 1.0) * 0.02 * sin(3.14159 * t);
        c[i] = x >= 0.0 && x < 1.0 ? from(vec2(x, uv.y))[i] : to(vec2(x - way, uv.y))[i];
    }
    return vec4(c, 1.0);
})"},
};

}  // namespace

std::span<const TransitionEntry> digitalTransitions() { return kEntries; }

}  // namespace kortavo::render
