// Transitions that move the pictures, on the canvas or in depth.
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

using enum TransitionGroup;

constexpr TransitionEntry kEntries[] = {
    {"push-left", "Push left", Move, R"(
vec4 transition(vec2 uv) {
    float x = uv.x + smoothstep(0.0, 1.0, progress);
    return x < 1.0 ? from(vec2(x, uv.y)) : to(vec2(x - 1.0, uv.y));
})"},
    {"push-right", "Push right", Move, R"(
vec4 transition(vec2 uv) {
    float x = uv.x - smoothstep(0.0, 1.0, progress);
    return x >= 0.0 ? from(vec2(x, uv.y)) : to(vec2(x + 1.0, uv.y));
})"},
    {"push-up", "Push up", Move, R"(
vec4 transition(vec2 uv) {
    float y = uv.y + smoothstep(0.0, 1.0, progress);
    return y < 1.0 ? from(vec2(uv.x, y)) : to(vec2(uv.x, y - 1.0));
})"},
    {"push-down", "Push down", Move, R"(
vec4 transition(vec2 uv) {
    float y = uv.y - smoothstep(0.0, 1.0, progress);
    return y >= 0.0 ? from(vec2(uv.x, y)) : to(vec2(uv.x, y + 1.0));
})"},
    {"cover", "Cover", Move, R"(
vec4 transition(vec2 uv) {
    float edge = 1.0 - smoothstep(0.0, 1.0, progress);
    if (uv.x >= edge) return to(vec2(uv.x - edge, uv.y));
    float shade = 1.0 - 0.45 * smoothstep(0.12, 0.0, edge - uv.x) * min(progress * 10.0, 1.0);
    return vec4(from(vec2(uv.x + (1.0 - edge) * 0.25, uv.y)).rgb * shade, 1.0);
})"},
    {"whip", "Whip pan", Move, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.0, 1.0, progress), speed = sin(3.14159 * t) * 0.35;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 16; i++) {
        float x = clamp(uv.x + t + (float(i) / 16.0 - 0.5) * speed, 0.0, 2.0);
        sum += x < 1.0 ? from(vec2(x, uv.y)) : to(vec2(x - 1.0, uv.y));
    }
    return sum / 16.0;
})"},
    {"film", "Film roll", Move, R"(
vec4 transition(vec2 uv) {
    float t = progress < 0.5 ? 4.0 * progress * progress * progress : 1.0 - pow(2.0 - 2.0 * progress, 3.0) / 2.0;
    float y = uv.y + t * 3.0, page = floor(y), blur = sin(3.14159 * progress) * 0.08;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 10; i++) {
        float row = y + (float(i) / 9.0 - 0.5) * blur, which = floor(row);
        vec2 p = vec2(uv.x, row - which);
        sum += mod(which, 2.0) < 0.5 ? from(p) : to(p);
    }
    return sum / 10.0;
})"},
    {"whip-up", "Whip up", Move, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), speed = swell() * 0.4;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 16; i++) {
        float y = clamp(uv.y + t + (float(i) / 15.0 - 0.5) * speed, 0.0, 2.0);
        sum += y < 1.0 ? from(vec2(uv.x, y)) : to(vec2(uv.x, y - 1.0));
    }
    return sum / 16.0;
})"},
    {"whip-slant", "Whip slant", Move, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), speed = swell() * 0.35;
    vec4 sum = vec4(0.0);
    // Two pictures further everything is where it was.
    for (int i = 0; i < 16; i++) sum += both(folded(uv + vec2(1.0, -1.0) * (2.0 * t + (float(i) / 15.0 - 0.5) * speed)), smoothstep(0.4, 0.6, t));
    return sum / 16.0;
})"},
    {"parallax", "Parallax", Move, R"(
vec4 transition(vec2 uv) {
    float edge = 1.0 - eased(progress);
    if (uv.x >= edge) return to(vec2(uv.x - edge * 0.45, uv.y));
    float shade = 1.0 - 0.5 * exp((uv.x - edge) * 25.0) * min(swell() * 3.0, 1.0);
    return vec4(from(vec2(uv.x + (1.0 - edge) * 0.45, uv.y)).rgb * shade, 1.0);
})"},
    {"uncover", "Uncover", Move, R"(
vec4 transition(vec2 uv) {
    float edge = 1.0 - eased(progress);
    if (uv.x < edge) return from(vec2(uv.x + 1.0 - edge, uv.y));
    float shade = 1.0 - 0.6 * exp((edge - uv.x) * 14.0) * edge - 0.25 * edge;
    return vec4(to(vec2(uv.x - edge * 0.25, uv.y)).rgb * shade, 1.0);
})"},
    {"stack", "Card stack", Move, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), edge = 1.0 - t;
    if (uv.y >= edge) return to(vec2(uv.x, uv.y - edge));
    vec2 q = 0.5 + (uv - 0.5) * (1.0 + 0.25 * t), inside = step(vec2(0.0), q) * step(q, vec2(1.0));
    float shade = (1.0 - 0.55 * t) * (1.0 - 0.5 * exp((uv.y - edge) * 20.0) * min(t * 5.0, 1.0));
    return vec4(from(q).rgb * inside.x * inside.y * shade, 1.0);
})"},
    {"split", "Split", Move, R"(
vec4 transition(vec2 uv) {
    float way = uv.y < 0.5 ? 1.0 : -1.0, x = uv.x + way * eased(progress);
    return x >= 0.0 && x < 1.0 ? from(vec2(x, uv.y)) : to(vec2(x - way, uv.y));
})"},
    {"columns", "Columns", Move, R"(
vec4 transition(vec2 uv) {
    float column = floor(uv.x * 6.0), way = mod(column, 2.0) < 0.5 ? 1.0 : -1.0;
    float y = uv.y + way * eased(clamp(progress * 1.5 - column * 0.1, 0.0, 1.0));
    return y >= 0.0 && y < 1.0 ? from(vec2(uv.x, y)) : to(vec2(uv.x, y - way));
})"},
    {"bounce", "Bounce", Move, R"(
vec4 transition(vec2 uv) {
    float x = uv.x + 1.0 - exp(-4.0 * progress) * cos(8.0 * progress) * (1.0 - progress);
    return x < 1.0 ? from(vec2(abs(x), uv.y)) : to(folded(vec2(x - 1.0, uv.y)));
})"},
    {"shake", "Shake", Move, R"(
vec4 transition(vec2 uv) {
    float s = swell();
    vec2 jolt = (vec2(cloud(vec2(progress * 16.0, 3.0)), cloud(vec2(progress * 16.0, 40.0))) - 0.5) * 0.45 * s;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 10; i++) {
        vec2 p = 0.5 + (uv - 0.5) * (1.0 - 0.12 * s) + jolt * (0.7 + 0.6 * float(i) / 9.0);
        sum += both(folded(p), step(0.5, progress));
    }
    return sum / 10.0;
})"},
    {"zoom", "Zoom in", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = progress < 0.5 ? 2.0 * progress * progress : 1.0 - 2.0 * (1.0 - progress) * (1.0 - progress);
    vec4 a = vec4(0.0), b = vec4(0.0);
    for (int i = 0; i < 8; i++) {
        float blur = float(i) / 8.0 * 0.25 * (1.0 - abs(2.0 * t - 1.0));
        a += from(0.5 + (uv - 0.5) * (1.0 - t * 0.7) * (1.0 - blur));
        b += to(0.5 + (uv - 0.5) * (1.7 - t * 0.7) * (1.0 - blur));
    }
    return mix(a, b, smoothstep(0.35, 0.65, t)) / 8.0;
})"},
    {"spin", "Spin", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.0, 1.0, progress), zoom = 1.0 - 0.35 * sin(3.14159 * t);
    return mix(from(turned(uv, t * 1.6, zoom)), to(turned(uv, (t - 1.0) * 1.6, zoom)), smoothstep(0.4, 0.6, t));
})"},
    {"zoom-out", "Zoom out", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), s = swell();
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 12; i++) {
        vec2 p = (uv - 0.5) * (1.0 + float(i) / 11.0 * 0.3 * s);
        sum += mix(from(folded(0.5 + p * (1.0 + 2.0 * t))), to(0.5 + p * mix(0.35, 1.0, t)), smoothstep(0.35, 0.65, t));
    }
    return sum / 12.0;
})"},
    {"punch", "Punch in", Zoom, R"(
vec4 transition(vec2 uv) {
    bool next = progress >= 0.5;
    float hit = pow(next ? 2.0 - 2.0 * progress : 2.0 * progress, 3.0);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        float scale = 1.0 - hit * ((next ? 0.2 : 0.4) + 0.12 * float(i) / 7.0);
        vec2 p = uv - 0.5;
        vec2 r = 0.5 + p * (scale - 0.04 * hit), g = 0.5 + p * scale, b = 0.5 + p * (scale + 0.04 * hit);
        sum += next ? vec3(to(r).r, to(g).g, to(b).b) : vec3(from(r).r, from(g).g, from(b).b);
    }
    return vec4(sum / 8.0, 1.0);
})"},
    {"lens-zoom", "Lens zoom", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress);
    vec2 p = spot(uv);
    p *= 1.0 + 1.8 * swell() * dot(p, p);
    return mix(from(folded(back(p * exp2(-1.8 * t)))), to(folded(back(p * exp2(1.8 * (1.0 - t))))), smoothstep(0.4, 0.6, t));
})"},
    {"spin-blur", "Spin blur", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = eased(progress), s = swell(), next = smoothstep(0.42, 0.58, t);
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 16; i++) {
        float more = (float(i) / 15.0 - 0.5) * 0.5 * s;
        sum += mix(from(folded(turned(uv, t * 3.14159 + more, 1.0 - 0.3 * s))), to(folded(turned(uv, (t - 1.0) * 3.14159 + more, 1.0 - 0.3 * s))), next);
    }
    return sum / 16.0;
})"},
    {"newspaper", "Newspaper", Zoom, R"(
vec4 transition(vec2 uv) {
    float t = 1.0 - pow(1.0 - progress, 3.0);
    vec2 q = turned(uv, (1.0 - t) * 9.42478, 1.0 / max(t, 0.001)), inside = step(vec2(-0.0001), q) * step(q, vec2(1.0001));
    return inside.x * inside.y > 0.5 && progress > 0.0 ? to(q) : vec4(from(uv).rgb * (1.0 - 0.6 * t), 1.0);
})"},
    {"portal", "Portal", Zoom, R"(
vec4 transition(vec2 uv) {
    float zoom = exp2(3.0 * eased(progress));
    vec2 q = 0.5 + (uv - 0.5) * 8.0 / zoom, edge = abs(q - 0.5);
    float soft = 0.04 * (1.0 - progress) + 0.0005;
    float inside = (1.0 - smoothstep(0.5, 0.5 + soft, max(edge.x, edge.y))) * smoothstep(0.0, 0.3, progress);
    return mix(from(0.5 + (uv - 0.5) / zoom), to(q), inside);
})"},
    {"cube", "Cube", Depth, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.0, 1.0, progress) * 1.570796;
    float half_ = aspect * 0.5, away = 0.352 * sin(3.14159 * progress);
    vec3 a = card(uv, -t, -sin(t) * half_, away + (1.0 - cos(t)) * half_), b = card(uv, 1.570796 - t, cos(t) * half_, away + (1.0 - sin(t)) * half_);
    if (progress <= 0.001) return from(uv);
    if (progress >= 0.999) return to(uv);
    if (a.z > 0.0) return vec4(from(a.xy).rgb * a.z, 1.0);
    return b.z > 0.0 ? vec4(to(b.xy).rgb * b.z, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
})"},
    {"flip", "Flip", Depth, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.0, 1.0, progress), wide = abs(cos(t * 3.14159));
    vec2 p = uv - 0.5;
    float depth = 1.0 + p.x * 0.7 * sin(t * 3.14159) * (t < 0.5 ? 1.0 : -1.0);
    vec2 q = vec2(p.x / max(wide, 0.001), p.y * depth) + 0.5;
    if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) return vec4(0.0, 0.0, 0.0, 1.0);
    return vec4((t < 0.5 ? from(q) : to(q)).rgb * (0.4 + 0.6 * wide), 1.0);
})"},
    {"page", "Page turn", Depth, R"(
vec4 transition(vec2 uv) {
    // The page is rolled over a cylinder that goes to the left.
    const float kRadius = 0.09;
    float t = eased(progress), roll = mix(1.0, -0.13, t) + (0.5 - uv.y) * 0.16 * swell(), d = uv.x - roll;
    float top = d < 0.0 ? 3.14159 * kRadius - d : d < kRadius ? kRadius * (3.14159 - asin(d / kRadius)) : 9.0;
    if (roll + top <= 1.0) {
        float light = d < 0.0 ? 1.0 - 0.15 * exp(d * 9.0) : 0.85 - 0.45 * d / kRadius;
        return vec4(mix(from(vec2(roll + top, uv.y)).rgb, vec3(0.94), 0.8) * light, 1.0);
    }
    float under = d < 0.0 ? uv.x : d < kRadius ? roll + kRadius * asin(d / kRadius) : 9.0;
    if (under <= 1.0) {
        // The shadow of the edge that lies over it.
        float edge = roll + top - 1.0;
        return vec4(from(vec2(under, uv.y)).rgb * (1.0 - 0.45 * exp(-edge * 16.0) * min(swell() * 3.0, 1.0)), 1.0);
    }
    return vec4(to(uv).rgb * (1.0 - 0.5 * exp(-max(d - kRadius, 0.0) * 12.0) * min(swell() * 3.0, 1.0)), 1.0);
})"},
    {"accordion", "Accordion", Depth, R"(
vec4 transition(vec2 uv) {
    float edge = 1.0 - eased(progress);
    bool old = uv.x < edge;
    float wide = old ? edge : 1.0 - edge, x = (old ? uv.x : uv.x - edge) / max(wide, 0.0001), bend = 1.0 - wide;
    float leaf = abs(fract(x * 3.0) * 2.0 - 1.0), side = step(0.5, fract(x * 3.0));
    float y = 0.5 + (uv.y - 0.5) * (1.0 + 0.3 * leaf * bend);
    if (y < 0.0 || y > 1.0) return vec4(0.0, 0.0, 0.0, 1.0);
    vec2 p = vec2(x, y);
    return vec4((old ? from(p) : to(p)).rgb * (1.0 - bend * (0.2 + 0.45 * side)), 1.0);
})"},
    {"carousel", "Carousel", Depth, R"(
vec4 transition(vec2 uv) {
    if (progress <= 0.001) return from(uv);
    if (progress >= 0.999) return to(uv);
    float t = eased(progress), away = 0.9 * swell();
    vec3 a = card(uv, -t * 1.1, -t * 1.7 * aspect, away + t), b = card(uv, (1.0 - t) * 1.1, (1.0 - t) * 1.7 * aspect, away + 1.0 - t);
    vec3 ground = vec3(0.05) * (1.0 - length(uv - 0.5));
    if (t < 0.5 ? a.z > 0.0 : b.z <= 0.0 && a.z > 0.0) return vec4(from(a.xy).rgb * a.z, 1.0);
    return vec4(b.z > 0.0 ? to(b.xy).rgb * b.z : ground, 1.0);
})"},
    {"swing", "Swing open", Depth, R"(
vec4 transition(vec2 uv) {
    if (progress <= 0.001) return from(uv);
    float half_ = aspect * 0.5, turn = eased(progress) * (3.15 - atan(1.6, half_));  // until it is seen from its edge
    // It hangs at the left edge and goes away from the eye.
    vec3 door = card(uv, turn, (cos(turn) - 1.0) * half_, sin(turn) * half_);
    return door.z > 0.0 ? vec4(from(door.xy).rgb * door.z, 1.0) : vec4(to(uv).rgb * (0.45 + 0.55 * eased(progress)), 1.0);
})"},
    {"tiles", "Tiles", Depth, R"(
vec4 transition(vec2 uv) {
    vec2 many = aspect > 1.0 ? vec2(6.0, 4.0) : vec2(4.0, 6.0), cell = floor(uv * many), f = fract(uv * many) - 0.5;
    float t = eased(clamp(progress * 1.8 - (cell.x / (many.x - 1.0) + cell.y / (many.y - 1.0)) * 0.4, 0.0, 1.0));
    float wide = abs(cos(t * 3.14159)), lean = 1.0 + f.x * 0.5 * sin(t * 3.14159) * (t < 0.5 ? 1.0 : -1.0);
    f = vec2(f.x / max(wide, 0.001), f.y * lean);
    if (abs(f.x) > 0.5001 || abs(f.y) > 0.5001) return vec4(0.03, 0.03, 0.035, 1.0);
    vec2 p = (cell + 0.5 + f) / many;
    return vec4((t < 0.5 ? from(p) : to(p)).rgb * (0.45 + 0.55 * wide), 1.0);
})"},
};

}  // namespace

std::span<const TransitionEntry> motionTransitions() { return kEntries; }

}  // namespace kortavo::render
