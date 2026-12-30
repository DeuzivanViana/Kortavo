// Transitions that bend the pictures, or look like paper, smoke or glass.
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

using enum TransitionGroup;

constexpr TransitionEntry kEntries[] = {
    {"ripple", "Ripple", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);
    float r = length(p), reach = progress * 1.4;
    float wave = sin((r - reach) * 45.0) * exp(-abs(r - reach) * 9.0) * 0.03 * sin(3.14159 * progress);
    vec2 q = uv + p / max(r, 0.001) * wave;
    return mix(from(q), to(q), smoothstep(0.08, -0.08, r - reach + 0.1));
})"},
    {"swirl", "Swirl", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);
    float turn = sin(3.14159 * progress) * 7.0 * max(0.0, 1.0 - length(p) * 1.2);
    p = vec2(p.x * cos(turn) - p.y * sin(turn), p.x * sin(turn) + p.y * cos(turn));
    vec2 q = 0.5 + p / vec2(aspect, 1.0);
    return mix(from(q), to(q), smoothstep(0.3, 0.7, progress));
})"},
    {"liquid", "Liquid", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 2.2;
    vec2 flow = vec2(cloud(p + progress), cloud(p + 40.0 - progress));
    flow = vec2(cloud(p + flow * 2.0), cloud(p + 20.0 + flow * 2.0)) - 0.5;
    float t = eased(progress);
    return mix(from(folded(uv + flow * t * 0.9)), to(folded(uv - flow * (1.0 - t) * 0.9)), smoothstep(0.0, 0.3, t * 1.3 - clamp(flow.x + 0.5, 0.0, 1.0)));
})"},
    {"elastic", "Elastic", Warp, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress);
    vec4 a = from(vec2(pow(max(uv.x, 0.0001), 1.0 + 7.0 * t), uv.y)), b = to(vec2(1.0 - pow(max(1.0 - uv.x, 0.0001), 8.0 - 7.0 * t), uv.y));
    return mix(a, b, smoothstep(0.0, 0.5, t * 1.5 - 1.0 + uv.x));
})"},
    {"glass-ball", "Glass ball", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv), middle = vec2(mix(-0.5, 0.5, progress) * (aspect + 1.02), 0.0), d = p - middle;
    float r = length(d) / 0.48;
    if (r >= 1.0) return both(uv, 1.0 - smoothstep(-0.004, 0.004, d.x));
    vec3 c = to(folded(back(middle + d * (0.45 + 0.9 * pow(r, 4.0))))).rgb;
    float glint = exp(-dot(d - vec2(-0.16, -0.2), d - vec2(-0.16, -0.2)) * 160.0);
    return vec4(min(c * (1.08 - 0.55 * pow(r, 6.0)) + glint * 0.6, 1.0), 1.0);
})"},
    {"morph", "Morph", Warp, R"(
vec4 transition(vec2 uv) {
    vec3 a = from(uv).rgb, b = to(uv).rgb;
    vec2 pull = vec2(lumaOf(a) - lumaOf(b), a.r - b.b) * 0.35;
    float t = eased(progress);
    return mix(from(folded(uv + pull * t)), to(folded(uv - pull * (1.0 - t))), t);
})"},
    {"kaleidoscope", "Mirrors", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv);
    float angle = abs(mod(atan(p.y, p.x) + progress * 3.0, 1.0472) - 0.5236);
    vec2 mirrors = back(length(p) * vec2(cos(angle), sin(angle)) * 0.9 + vec2(progress * 0.3, 0.0));
    float t = smoothstep(0.4, 0.6, progress), s = smoothstep(0.1, 0.6, swell());
    return mix(both(uv, t), both(folded(mirrors), t), s);
})"},
    {"heat", "Heat haze", Warp, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv), rising = vec2(p.x * 7.0, p.y * 4.0 + progress * 7.0);
    float s = swell(), haze = cloud(rising) - 0.5;
    vec2 q = folded(uv + vec2(haze, cloud(rising + 30.0) - 0.5) * 0.16 * s);
    vec4 c = both(q, smoothstep(0.0, 0.4, progress * 1.8 - 0.2 - (1.0 - uv.y) - haze * 0.4));
    return vec4(min(c.rgb * mix(vec3(1.0), vec3(1.18, 1.02, 0.86), s), 1.0), 1.0);
})"},
    {"black-hole", "Black hole", Warp, R"(
vec4 transition(vec2 uv) {
    float pull = pow(1.0 - abs(progress * 2.0 - 1.0), 2.0), r = length(spot(uv)) / min(aspect, 1.0);
    float way = progress < 0.5 ? 1.0 : -1.0;
    vec2 p = turned(uv, way * pull * 2.5 / (r + 0.25), 1.0 + pull * 0.2 / (r * r + 0.04)), inside = step(vec2(0.0), p) * step(p, vec2(1.0));
    float dark = 1.0 - smoothstep(0.0, 0.1, pull * 0.6 - r) * min(pull * 10.0, 1.0);
    return vec4(both(p, step(0.5, progress)).rgb * inside.x * inside.y * dark, 1.0);
})"},
    {"ribbed", "Ribbed", Warp, R"(
vec4 transition(vec2 uv) {
    float s = smoothstep(0.0, 0.7, swell()), t = smoothstep(0.35, 0.65, progress), rib = fract(uv.x * aspect * 14.0) - 0.5;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 8; i++) {
        vec2 bent = vec2(rib * (0.32 + 0.04 * float(i)) / aspect, (float(i) / 7.0 - 0.5) * 0.03) * s;
        sum += both(folded(uv + bent), t);
    }
    return vec4(min(sum.rgb / 8.0 * (1.0 + (0.12 - 0.9 * rib * rib - 0.16 * rib) * s), 1.0), 1.0);
})"},
    {"burn", "Burn", Texture, R"(
float smoke(vec2 p) {
    vec2 cell = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(noise(cell), noise(cell + vec2(1.0, 0.0)), f.x), mix(noise(cell + vec2(0.0, 1.0)), noise(cell + 1.0), f.x), f.y);
}
vec4 transition(vec2 uv) {
    vec2 p = uv * vec2(aspect, 1.0);
    float burnt = smoke(p * 5.0) * 0.6 + smoke(p * 13.0) * 0.3 + smoke(p * 31.0) * 0.1 - progress * 1.2 + 0.1;
    vec3 fire = vec3(1.0, 0.5, 0.12) * smoothstep(0.09, 0.0, abs(burnt)) * step(0.001, progress) * step(progress, 0.999);
    return vec4(mix(to(uv).rgb, from(uv).rgb, smoothstep(0.0, 0.03, burnt)) + fire, 1.0);
})"},
    {"ink", "Ink", Texture, R"(
vec4 transition(vec2 uv) {
    vec2 p = uv * vec2(aspect, 1.0);
    float spread = cloud(p * 4.0) * 0.66 + distance(uv, vec2(0.5)) * 0.8;
    float wet = smoothstep(0.0, 0.05, progress * 1.4 - spread);
    float rim = wet * (1.0 - smoothstep(0.05, 0.2, progress * 1.4 - spread));
    return vec4(mix(from(uv).rgb, to(uv).rgb, wet) * (1.0 - 0.6 * rim), 1.0);
})"},
    {"paper", "Torn paper", Texture, R"(
vec4 transition(vec2 uv) {
    float rough = (cloud(vec2(uv.y * 5.0, 3.0)) - 0.5) * 0.16 + (cloud(spot(uv) * 45.0) - 0.5) * 0.03;
    float d = eased(progress) * 1.34 - 0.17 - uv.x - rough;
    if (d > 0.0) return vec4(to(uv).rgb * (1.0 - 0.45 * exp(-d * 28.0)), 1.0);
    float fibre = 1.0 - smoothstep(0.02, 0.034, -d + (cloud(spot(uv) * 22.0 + 9.0) - 0.5) * 0.02);
    return vec4(mix(from(uv).rgb, vec3(0.93, 0.92, 0.89) - 0.1 * noise(floor(uv * size * 0.5)), fibre), 1.0);
})"},
    {"smoke", "Smoke", Texture, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 2.0 + vec2(0.0, progress * 1.6);
    vec2 bend = vec2(cloud(p + 3.0), cloud(p + 50.0));
    float thick = cloud(p + bend * 1.6), s = pow(swell(), 1.7);
    float cover = smoothstep(0.0, 0.55, s * 1.5 - 1.0 + thick * 0.9) * smoothstep(0.0, 0.3, s);
    vec3 smoke_ = mix(vec3(0.16, 0.17, 0.2), vec3(0.86, 0.87, 0.9), smoothstep(0.2, 0.8, cloud(p * 1.7 + bend * 2.5)));
    return vec4(mix(both(uv, smoothstep(0.4, 0.6, progress)).rgb, smoke_, cover), 1.0);
})"},
    {"brush", "Brush", Texture, R"(
vec4 transition(vec2 uv) {
    float line = uv.y + (cloud(vec2(uv.x * 3.0, 1.0)) - 0.5) * 0.05, stroke = clamp(floor(line * 5.0), 0.0, 4.0);
    float along = mod(stroke, 2.0) < 0.5 ? uv.x : 1.0 - uv.x;
    float open = clamp(progress * 1.8 - stroke * 0.2, 0.0, 1.0), bristles = cloud(vec2(along * 1.5 + stroke * 9.0, uv.y * 60.0));
    float d = open * 1.42 - along - clamp(bristles, 0.0, 1.0) * 0.4;
    return vec4(both(uv, smoothstep(0.0, 0.02, d)).rgb * (1.0 - 0.3 * (1.0 - smoothstep(0.0, 0.05, abs(d))) * swell()), 1.0);
})"},
    {"film-burn", "Film burn", Texture, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv);
    float s = pow(swell(), 1.8), blob = cloud(p * 1.8 + vec2(progress * 2.4, -progress)) * 0.7 + cloud(p * 4.0 - progress * 2.0) * 0.3;
    float heat = smoothstep(0.0, 0.7, s * 1.25 - 1.0 + blob * 1.15) * smoothstep(0.0, 0.4, s);
    vec3 fire = vec3(smoothstep(0.0, 0.35, heat), smoothstep(0.12, 0.75, heat), smoothstep(0.5, 1.0, heat));
    return vec4(1.0 - (1.0 - both(uv, smoothstep(0.42, 0.58, progress)).rgb) * (1.0 - fire), 1.0);
})"},
    {"wind", "Wind", Texture, R"(
vec4 transition(vec2 uv) {
    vec2 grain = floor(spot(uv) * 260.0);
    float gust = noise(vec2(floor(uv.y * 110.0), 7.0)) * 0.7 + noise(grain + 300.0) * 0.3;
    float gone = progress * 1.75 - uv.x - gust * 0.5, blown = smoothstep(0.0, 0.25, gone);
    return mix(from(vec2(max(uv.x - blown * 0.25 * gust, 0.0), uv.y)), to(uv), smoothstep(0.3, 1.0, blown));
})"},
    {"old-film", "Old film", Texture, R"(
vec4 transition(vec2 uv) {
    float s = smoothstep(0.0, 0.5, swell()), tick = floor(progress * 18.0);
    vec2 p = uv + (vec2(noise(vec2(tick, 1.0)), noise(vec2(tick, 2.0))) - 0.5) * 0.02 * s;
    float y = p.y + eased(progress) * 1.06;
    vec3 c = y < 1.0 ? from(vec2(p.x, y)).rgb : y < 1.06 && progress < 1.0 ? vec3(0.02) : to(vec2(p.x, y - 1.06)).rgb;
    c = mix(c, lumaOf(c) * vec3(1.12, 0.96, 0.72), 0.85 * s) * (1.0 - 0.25 * s * noise(vec2(tick, 5.0)));
    float scratch = 1.0 - smoothstep(0.0, 0.0015, abs(uv.x - noise(vec2(tick, 11.0)))), speck = step(0.9985, noise(floor(spot(uv) * 130.0) + 200.0 + tick * 19.0));
    c += (scratch * 0.35 + speck * 0.8 + (noise(floor(spot(uv) * 400.0) + 500.0 + tick) - 0.5) * 0.14) * s;
    return vec4(clamp(c * (1.0 - s * 1.1 * pow(length(uv - 0.5), 2.0)), 0.0, 1.0), 1.0);
})"},
    {"shatter", "Shatter", Texture, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv) * 5.0, cell = floor(p), mine = vec2(0.0);
    float near = 9.0, second = 9.0;
    for (int i = 0; i < 9; i++) {
        vec2 other = cell + vec2(i % 3, i / 3) - 1.0, seed = other + 0.1 + 0.8 * vec2(noise(other + 100.0), noise(other + 170.0));
        float d = distance(p, seed);
        if (d < near) { second = near; near = d; mine = seed; }
        else second = min(second, d);
    }
    float wait = min(length(mine) / (2.5 * length(vec2(aspect, 1.0)) + 1.0), 1.0) * 0.45, chance = noise(floor(mine) + 60.0);
    float t = clamp(progress * 1.45 - wait, 0.0, 1.0), crack = 1.0 - smoothstep(0.0, 0.05, second - near);
    vec2 away = mine / max(length(mine), 0.1);
    vec3 shard = from(folded(uv - (away * 0.25 + vec2(0.0, -0.3 * t)) * t * (0.5 + chance))).rgb * (1.0 + (chance - 0.5) * 1.2 * smoothstep(0.0, 0.3, t));
    shard += crack * 0.7 * smoothstep(0.0, 0.1, t);
    float left_ = smoothstep(0.0, 0.03, second - near - smoothstep(0.25, 1.0, t) * 1.6);
    return vec4(mix(to(uv).rgb, min(shard, 1.0), t <= 0.25 ? 1.0 : left_ * step(t, 0.999)), 1.0);
})"},
};

}  // namespace

std::span<const TransitionEntry> matterTransitions() { return kEntries; }

}  // namespace kortavo::render
