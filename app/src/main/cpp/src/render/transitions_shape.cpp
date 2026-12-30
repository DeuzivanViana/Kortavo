// Transitions with an edge that goes over the canvas, or many of them.
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

using enum TransitionGroup;

constexpr TransitionEntry kEntries[] = {
    {"wipe", "Wipe", Wipe, R"(
vec4 transition(vec2 uv) {
    return mix(from(uv), to(uv), smoothstep(0.0, 0.06, progress * 1.06 - uv.x));
})"},
    {"clock", "Clock", Wipe, R"(
vec4 transition(vec2 uv) {
    float angle = atan(uv.x - 0.5, 0.5 - uv.y) / 6.283185;
    return mix(to(uv), from(uv), smoothstep(progress - 0.005, progress + 0.005, fract(angle + 1.0)));
})"},
    {"blinds", "Blinds", Wipe, R"(
vec4 transition(vec2 uv) {
    float slat = fract(uv.y * 9.0), wait = floor(uv.y * 9.0) / 9.0 * 0.3;
    return mix(from(uv), to(uv), step(slat, clamp((progress - wait) / 0.7, 0.0, 1.0) * 1.001));
})"},
    {"slant", "Slanted", Wipe, R"(
vec4 transition(vec2 uv) {
    float edge = progress * 1.7 - 0.35, place = (uv.x + uv.y * 0.4) / 1.4 * 1.35 - 0.1;
    float line = smoothstep(0.02, 0.0, abs(place - edge)) * sin(3.14159 * progress);
    return vec4(mix(place < edge ? to(uv).rgb : from(uv).rgb, vec3(1.0), line), 1.0);
})"},
    {"doors", "Doors", Wipe, R"(
vec4 transition(vec2 uv) {
    float open = smoothstep(0.0, 1.0, progress) * 0.5, side = uv.x < 0.5 ? 1.0 : -1.0;
    vec2 door = vec2(uv.x + side * open, uv.y);
    bool isDoor = side > 0.0 ? door.x < 0.5 : door.x > 0.5;
    if (isDoor) return from(door);
    vec4 behind = to(0.5 + (uv - 0.5) * (1.15 - 0.15 * progress));
    return vec4(behind.rgb * (0.5 + 0.5 * progress), 1.0);
})"},
    {"wipe-up", "Wipe up", Wipe, "vec4 transition(vec2 uv) { return both(uv, smoothstep(0.0, 0.06, progress * 1.06 - 1.0 + uv.y)); }"},
    {"soft-wipe", "Soft wipe", Wipe, "vec4 transition(vec2 uv) { return both(uv, smoothstep(0.0, 0.6, progress * 1.6 - (uv.x * 0.75 + uv.y * 0.25))); }"},
    {"middle", "Middle", Wipe, "vec4 transition(vec2 uv) { return both(uv, smoothstep(0.0, 0.02, eased(progress) * 1.02 - abs(uv.x - 0.5) * 2.0)); }"},
    {"shutters", "Shutters", Wipe, R"(
vec4 transition(vec2 uv) {
    float open = clamp(progress * 1.4 - floor(uv.x * 10.0) / 9.0 * 0.4, 0.0, 1.0), place = fract(uv.x * 10.0);
    float shade = 1.0 - 0.45 * sin(3.14159 * open) * (1.0 - place);
    return place < open ? to(uv) : vec4(from(uv).rgb * shade, 1.0);
})"},
    {"fan", "Fan", Wipe, R"(
vec4 transition(vec2 uv) {
    float place = atan(1.02 - uv.y, (0.5 - uv.x) * aspect) / 3.14159;
    return both(uv, smoothstep(0.0, 0.015, eased(progress) * 1.015 - place));
})"},
    {"stripes", "Stripes", Wipe, R"(
vec4 transition(vec2 uv) {
    float place = (uv.x + uv.y) * 0.5, open = clamp(progress * 1.6 - place * 0.6, 0.0, 1.0);
    return fract((uv.x * aspect + uv.y) * 6.0) < open ? to(uv) : from(uv);
})"},
    {"zigzag", "Zigzag", Wipe, R"(
vec4 transition(vec2 uv) {
    return both(uv, smoothstep(0.0, 0.006, progress * 1.13 - uv.x - abs(fract(uv.y * 5.0) - 0.5) * 0.24));
})"},
    {"wave", "Wave", Wipe, R"(
vec4 transition(vec2 uv) {
    float place = uv.x + 0.05 * sin(uv.y * 9.0 + progress * 9.0) + 0.02 * sin(uv.y * 21.0 - progress * 7.0);
    return both(uv, smoothstep(0.0, 0.01, eased(progress) * 1.16 - 0.08 - place));
})"},
    {"bands", "Bands", Wipe, R"(
vec4 transition(vec2 uv) {
    vec3 c = from(uv).rgb;
    float place = uv.x + (uv.y - 0.5) * 0.25;
    for (int i = 0; i < 5; i++) {
        float n = float(i), edge = mix(-0.13, 1.13, eased(clamp(progress * 1.5 - n * 0.125, 0.0, 1.0)));
        vec3 band = i == 0 ? vec3(0.09, 0.1, 0.13) : i == 1 ? vec3(0.16, 0.32, 0.42) : i == 2 ? vec3(0.85, 0.55, 0.33) : i == 3 ? vec3(0.95, 0.91, 0.84) : to(uv).rgb;
        c = mix(band, c, smoothstep(-0.002, 0.002, place - edge));
    }
    return vec4(c, 1.0);
})"},
    {"cinema", "Cinema", Wipe, R"(
vec4 transition(vec2 uv) {
    float closed = eased(min(2.3 * min(progress, 1.0 - progress), 1.0)) * 0.5;
    vec2 p = 0.5 + (uv - 0.5) * (1.0 - 0.12 * closed);
    return abs(uv.y - 0.5) > 0.5 - closed ? vec4(0.0, 0.0, 0.0, 1.0) : both(p, step(0.5, progress));
})"},
    {"iris", "Iris", Shape, R"(
vec4 transition(vec2 uv) {
    float reach = length(vec2(aspect, 1.0)) * 0.5 * progress * 1.05;
    return mix(to(uv), from(uv), smoothstep(reach - 0.02, reach, length((uv - 0.5) * vec2(aspect, 1.0))));
})"},
    {"heart", "Heart", Shape, R"(
vec4 transition(vec2 uv) {
    float reach = progress * progress * 3.2 + 0.0001;
    vec2 p = (uv - vec2(0.5, 0.52)) * vec2(aspect, 1.0) * 2.0 / reach;
    p = vec2(abs(p.x), 0.55 - p.y);
    float d = p.x + p.y > 1.0 ? length(p - vec2(0.25, 0.75)) - 0.35355
        : sqrt(min(dot(p - vec2(0.0, 1.0), p - vec2(0.0, 1.0)), dot(p - 0.5 * max(p.x + p.y, 0.0), p - 0.5 * max(p.x + p.y, 0.0)))) * sign(p.x - p.y);
    return progress > 0.99 ? to(uv) : mix(to(uv), from(uv), smoothstep(-0.01, 0.01, d));
})"},
    {"mosaic", "Mosaic", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 cell = floor(uv * vec2(aspect, 1.0) * 10.0);
    return mix(from(uv), to(uv), smoothstep(0.0, 0.2, progress * 1.2 - noise(cell)));
})"},
    {"diamond", "Diamond", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 p = abs(spot(uv));
    return both(uv, smoothstep(0.0, 0.01, eased(progress) * ((aspect + 1.0) * 0.5 + 0.01) - p.x - p.y));
})"},
    {"star", "Star", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(turned(uv, progress * 1.2566, 1.0));
    float angle = abs(mod(atan(p.x, -p.y) + 0.628318, 1.256637) - 0.628318), r = length(p);
    // How large a star has to be to touch this point.
    float needed = r * (cos(angle) + 2.674 * sin(angle)), most = length(vec2(aspect, 1.0)) * 1.2;
    return both(uv, smoothstep(0.0, 0.01, progress * progress * (most + 0.01) - needed));
})"},
    {"hexagons", "Hexagons", Shape, R"(
vec4 transition(vec2 uv) {
    const vec2 kStep = vec2(1.0, 1.7320508);
    vec2 p = spot(uv) * 7.0, a = mod(p, kStep) - kStep * 0.5, b = mod(p - kStep * 0.5, kStep) - kStep * 0.5;
    vec2 inCell = dot(a, a) < dot(b, b) ? a : b, cell = p - inCell, e = abs(inCell);
    float wait = min(length(cell) / (3.5 * length(vec2(aspect, 1.0)) + 1.0), 1.0) * 0.6, open = clamp(progress * 1.6 - wait, 0.0, 1.0);
    return both(uv, smoothstep(0.0, 0.02, open * 0.53 - max(dot(e, kStep * 0.5), e.x)));
})"},
    {"dots", "Halftone", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 16.0, cell = (floor(p) + 0.5) / 16.0;
    float open = clamp(progress * 1.7 - clamp(back(cell).x, 0.0, 1.0) * 0.7, 0.0, 1.0);
    return both(uv, smoothstep(0.0, 0.05, open * 0.77 - length(fract(p) - 0.5)));
})"},
    {"triangles", "Triangles", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 7.0, cell = floor(p), f = fract(p);
    float half_ = mod(cell.x + cell.y, 2.0) < 0.5 ? step(f.x, f.y) : step(f.x + f.y, 1.0);
    float turn = noise(cell + half_ * 37.0) * 0.4 + uv.x * 0.6;
    return both(uv, smoothstep(0.0, 0.2, progress * 1.2 - turn));
})"},
    {"checker", "Checkers", Shape, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 8.0, cell = floor(p), f = abs(fract(p) - 0.5);
    float open = eased(clamp(progress * 2.0 - mod(cell.x + cell.y, 2.0), 0.0, 1.0));
    return both(uv, smoothstep(0.0, 0.02, open * 0.52 - max(f.x, f.y)));
})"},
    {"rings", "Rings", Shape, R"(
vec4 transition(vec2 uv) {
    float ring = floor(length(spot(uv)) * 9.0), way = mod(ring, 2.0) < 0.5 ? 1.0 : -1.0;
    float t = eased(clamp(progress * 1.5 - min(ring / 12.0, 1.0) * 0.5, 0.0, 1.0));
    return mix(from(folded(turned(uv, way * t * 1.5708, 1.0))), to(folded(turned(uv, way * (t - 1.0) * 1.5708, 1.0))), smoothstep(0.3, 0.7, t));
})"},
};

}  // namespace

std::span<const TransitionEntry> shapeTransitions() { return kEntries; }

}  // namespace kortavo::render
