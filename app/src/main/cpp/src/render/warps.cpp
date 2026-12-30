#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

constexpr WarpEntry kWarps[] = {
    {"waves", "Waves", R"(
vec2 warp(vec2 p) {
    return 0.16 * vec2(sin(p.y * 5.0 + time * 0.9) + 0.5 * sin(p.y * 9.0 - time * 0.6), cos(p.x * 5.0 + time * 0.7) + 0.5 * cos(p.x * 8.0 + time * 1.1)) * 0.7;
})"},
    {"flow", "Flow", R"(
vec2 warp(vec2 p) {
    vec2 q = p * 1.7 + vec2(time * 0.11, -time * 0.08);
    vec2 far = vec2(soft(q), soft(q + 31.7)) - 0.5;
    return 0.5 * (vec2(soft(q * 1.3 + far * 2.0 + 7.3 + time * 0.06), soft(q * 1.3 + far * 2.0 + 51.9 - time * 0.05)) - 0.5);
})"},
    {"liquid", "Liquid", R"(
vec2 warp(vec2 p) {
    vec2 q = p * 2.2;
    for (int i = 1; i < 5; i++) q += 0.42 * vec2(sin(q.y * 1.7 + time * 0.35 + float(i)), cos(q.x * 1.4 - time * 0.28 + float(i)));
    return (q / 2.2 - p) * 0.6;
})"},
    {"cloth", "Cloth", R"(
vec2 warp(vec2 p) {
    float wave = sin(p.x * 4.5 + p.y * 1.6 - time * 1.4) + 0.45 * sin(p.x * 8.0 - p.y * 3.0 - time * 1.9 + 1.0);
    return 0.13 * vec2(wave * 0.35, wave);
})"},
    {"ripple", "Ripples", R"(
vec2 warp(vec2 p) {
    float r = length(p);
    return p / max(r, 0.02) * 0.05 * sin(r * 17.0 - time * 2.2) * smoothstep(0.0, 0.12, r) / (1.0 + r * 1.2);
})"},
    {"pulse", "Pulse", R"(
vec2 warp(vec2 p) {
    float r = length(p), push = 0.0;
    for (int i = 0; i < 2; i++) {
        float age = fract(time * 0.28 + float(i) * 0.5), front = age * 1.5;
        float x = (r - front) * 5.5;
        push += x * exp(-x * x) * (1.0 - age) * smoothstep(0.0, 0.12, age);
    }
    return -p / max(r, 0.02) * push * 0.3 * smoothstep(0.0, 0.1, r);
})"},
    {"swirl", "Swirl", R"(
vec2 warp(vec2 p) {
    vec2 eye = 0.16 * vec2(sin(time * 0.31), cos(time * 0.24)), q = p - eye;
    return spun(q, 2.0 * exp(-dot(q, q) * 5.0) * (0.75 + 0.25 * sin(time * 0.5))) - q;
})"},
    {"lens", "Lens", R"(
vec2 warp(vec2 p) {
    vec2 q = p - 0.3 * vec2(sin(time * 0.43), cos(time * 0.34) * 1.2);
    return -q * 0.95 * exp(-dot(q, q) * 9.0);
})"},
    {"gravity", "Gravity", R"(
vec2 warp(vec2 p) {
    vec2 push = vec2(0.0);
    for (int i = 0; i < 3; i++) {
        float n = float(i);
        vec2 q = p - 0.42 * vec2(sin(time * (0.21 + 0.06 * n) + n * 2.1), cos(time * (0.17 + 0.05 * n) + n * 2.6));
        push += q * 0.035 / (dot(q, q) + 0.03);
    }
    return push;
})"},
    {"breath", "Breathing", R"(
vec2 warp(vec2 p) {
    float r = dot(p, p);
    return p * (0.55 * sin(time * 0.8) * exp(-r * 2.0) + 0.12 * sin(time * 0.5 + r * 6.0));
})"},
    {"twist", "Twist", R"(
vec2 warp(vec2 p) { return spun(p, 0.9 * sin(p.y * 1.8 + time * 0.45) + 0.4 * sin(time * 0.3)) - p; }
)"},
    {"quake", "Glitch", R"(
vec2 warp(vec2 p) {
    float row = floor(p.y * 14.0), now = time * 1.6;
    float push = mix(noise(vec2(row, floor(now))), noise(vec2(row, floor(now) + 1.0)), smoothstep(0.55, 1.0, fract(now))) - 0.5;
    return vec2(push * step(0.45, noise(vec2(row, 3.0))) * 0.5, 0.0);
})"},
};

}  // namespace

std::span<const WarpEntry> warps() { return kWarps; }
const WarpEntry* findWarp(std::string_view id) { return findEntry(warps(), id); }

}  // namespace kortavo::render
