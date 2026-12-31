// What hits with the music. `amount` is strong when a hit comes and fades with it, so none of these needs a clock.
#include "render/effect_tables.h"

namespace kortavo::render {
namespace {

using timeline::Rhythm;

constexpr EffectEntry kEffects[] = {
    {"hit-bloom", "Bloom hit", EffectGroup::Beat, {{{"Radius", 0.2f, 3, 1}, {"From light", 0, 0.9f, 0.3f}, {"Zoom", 0, 1, 0.25f}}}, Color{255, 255, 255}, R"(
vec4 effect(vec2 uv) {
    vec2 p = middle + (uv - middle) * (1.0 - 0.15 * dial3 * amount);
    vec4 color = at(p);
    vec3 glow = lightAround(p, 0.11 * dial1, dial2) * ink * 5.0 * amount;
    return kept(lighter(color.rgb * (1.0 + 0.6 * amount), min(glow, vec3(1.0))), color.a);
})", Rhythm::Marks},
    {"hit-flash", "Flash hit", EffectGroup::Beat, {{{"Burns", 0, 1, 0.5f}}}, Color{255, 255, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 burnt = min(color.rgb * (1.0 + 5.0 * amount), vec3(color.a));
    return kept(mix(mix(color.rgb, ink * color.a, amount), burnt, dial1 * (1.0 - amount * 0.5)), color.a);
})", Rhythm::Marks},
    {"hit-zoom", "Zoom punch", EffectGroup::Beat, {{{"Size", 0.02f, 1, 0.3f}, {"Blur", 0, 1, 0.5f}, {"Colors", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 way = uv - middle;
    vec4 sum = vec4(0.0);
    float shift = noise(uv * size);
    for (int i = 0; i < 16; i++) {
        float zoom = 1.0 - amount * dial1 * (1.0 - dial2 * 0.7 * (float(i) + shift) / 16.0), more = amount * dial3 * 0.035;
        vec4 here = at(middle + way * zoom);
        sum += vec4(at(middle + way * (zoom - more)).r, here.g, at(middle + way * (zoom + more)).b, here.a);
    }
    return kept(sum.rgb / 16.0, sum.a / 16.0);
})", Rhythm::Marks},
    {"hit-shake", "Impact shake", EffectGroup::Beat, {{{"Speed", 4, 40, 22, DialKind::Number}, {"Turn", 0, 1, 0.3f}, {"Blur", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float t = max(since, 0.0) * dial1, seed = count * 7.0;
    vec2 way = normalize(vec2(noise(vec2(seed, 1.0)), noise(vec2(seed, 2.0))) - 0.5 + 0.001);
    vec2 jump = way * cos(t * 3.0) + vec2(-way.y, way.x) * sin(t * 4.3) * 0.5;
    vec2 p = turned(0.5 + (uv - 0.5) * (1.0 - 0.13 * amount), sin(t * 3.7) * 0.12 * dial2 * amount);
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 10; i++) sum += at(p + jump * amount * 0.055 * (1.0 - dial3 * float(i) / 9.0) / vec2(aspect, 1.0));
    return sum / 10.0;
})", Rhythm::Marks},
    {"hit-dark", "Blackout hit", EffectGroup::Beat, {{{"Middle stays", 0, 1, 0.4f}}}, Color{0, 0, 0}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float open_ = dial1 * (1.0 - smoothstep(0.05, 0.55, length((uv - middle) * vec2(aspect, 1.0))));
    return kept(mix(color.rgb, ink * color.a, amount * (1.0 - open_)), color.a);
})", Rhythm::Marks},
    {"hit-split", "Color kick", EffectGroup::Beat, {{{"Direction", -180, 180, 0, DialKind::Angle}, {"From the middle", 0, 1, 0}, {"Changes side", 0, 1, 1}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float side = dial3 > 0.5 && mod(count, 2.0) > 0.5 ? -1.0 : 1.0;
    return apart(uv, mix(towards(dial1), (uv - middle) * 1.6, dial2) * amount * 0.06 * side);
})", Rhythm::Marks},
    {"hit-negative", "Negative hit", EffectGroup::Beat, {{{"Gray", 0, 1, 1}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 gray = mix(color.rgb, vec3(lumaOf(color.rgb)), dial1);
    return kept(mix(color.rgb, color.a - gray, smoothstep(0.15, 0.45, amount)), color.a);
})", Rhythm::Marks},
    {"hit-impact", "Impact frame", EffectGroup::Beat, {{{"From light", 0.05f, 0.95f, 0.42f}, {"Lines", 0, 1, 0.6f}, {"Turns over", 0, 1, 1}}}, Color{255, 255, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 p = (uv - middle) * vec2(aspect, 1.0);
    float ray = floor((atan(p.y, p.x) / 6.283185 + 0.5) * 90.0), light = smoothstep(dial1 - 0.02, dial1 + 0.02, lumaOf(color.rgb) / max(color.a, 0.001));
    float line = step(0.6, noise(vec2(ray, count + 3.0))) * smoothstep(0.2, 0.55, length(p) * (0.7 + 0.6 * noise(vec2(ray, count))));
    light = abs(light - line * step(0.01, dial2) * step(1.0 - dial2, noise(vec2(ray, 8.0))));
    if (dial3 > 0.5 && mod(count, 2.0) > 0.5) light = 1.0 - light;
    return kept(mix(color.rgb, ink * light * color.a, smoothstep(0.1, 0.35, amount)), color.a);
})", Rhythm::Marks},
    {"hit-drain", "Color drain", EffectGroup::Beat, {{{"Contrast", 0, 2, 0.8f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float gray = lumaOf(color.rgb) / max(color.a, 0.001);
    gray = clamp((gray - 0.45) * (1.0 + dial1) + 0.45, 0.0, 1.0);
    return kept(mix(color.rgb, vec3(gray) * color.a, min(amount * 1.4, 1.0)), color.a);
})", Rhythm::Marks},
    {"hit-twist", "Twist hit", EffectGroup::Beat, {{{"Angle", 0, 90, 14, DialKind::Angle}, {"Blur", 0, 1, 0.6f}, {"Changes side", 0, 1, 1}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float side = dial3 > 0.5 && mod(count, 2.0) > 0.5 ? -1.0 : 1.0, shift = noise(uv * size);
    vec4 sum = vec4(0.0);
    vec2 p = middle + (uv - middle) * (1.0 - 0.2 * amount);
    for (int i = 0; i < 18; i++) sum += at(turned(p, radians(dial1) * side * amount * (1.0 - dial2 * (float(i) + shift) / 18.0)));
    return sum / 18.0;
})", Rhythm::Marks},
    {"hit-wave", "Shock wave", EffectGroup::Beat, {{{"Speed", 0.3f, 4, 1.6f, DialKind::Number}, {"Width", 0.02f, 0.4f, 0.12f}, {"Light", 0, 1, 0.4f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 p = (uv - middle) * vec2(aspect, 1.0);
    float r = length(p), front = max(since, 0.0) * dial1, near = (r - front) / dial2;
    float ring = exp(-near * near) * sqrt(max(amount, 0.0));
    vec4 color = apart(uv - p / max(r, 0.001) / vec2(aspect, 1.0) * ring * 0.07, p * ring * 0.03);
    return kept(color.rgb + ring * dial3 * 0.5 * color.a, color.a);
})", Rhythm::Marks},
    {"hit-slices", "Slice hit", EffectGroup::Beat, {{{"Slices", 2, 40, 9, DialKind::Count}, {"Upright", 0, 1, 0}, {"Colors", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float along = dial2 > 0.5 ? uv.x : uv.y, slice = floor(along * dial1);
    float push = (noise(vec2(slice, count * 3.0 + 1.0)) - 0.5) * 0.7 * amount;
    vec2 way = dial2 > 0.5 ? vec2(0.0, 1.0) : vec2(1.0, 0.0);
    return apart(uv + way * push, way * push * dial3 * 0.15);
})", Rhythm::Marks},
    {"hit-mirror", "Mirror hit", EffectGroup::Beat, {{{"Lasts", 0.05f, 0.9f, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float way = mod(count, 4.0);
    vec2 p = uv;
    if (way < 0.5) p.x = 0.5 - abs(uv.x - 0.5);
    else if (way < 1.5) p.x = 0.5 + abs(uv.x - 0.5);
    else if (way < 2.5) p.y = 0.5 - abs(uv.y - 0.5);
    else p = 0.5 - abs(uv - 0.5);
    return at(amount > (1.0 - dial1) * 0.35 ? p : uv);
})", Rhythm::Marks},
    {"hit-focus", "Focus hit", EffectGroup::Beat, {{{"Radius", 0.2f, 3, 1}, {"Light", 0, 1, 0.4f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 32; i++) {
        float r = sqrt((float(i) + 0.5) / 32.0), angle = float(i) * 2.39996;
        sum += at(uv + vec2(cos(angle) / aspect, sin(angle)) * r * 0.045 * dial1 * amount);
    }
    sum /= 32.0;
    return kept(sum.rgb * (1.0 + dial2 * amount), sum.a);
})", Rhythm::Marks},
    {"hit-screens", "Screens hit", EffectGroup::Beat, {{{"Most", 2, 6, 3, DialKind::Count}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float many = 1.0 + floor(smoothstep(0.05, 0.6, amount) * (dial1 - 1.0) + 0.5);
    return at(fract((uv - 0.5) * many + 0.5));
})", Rhythm::Marks},
};

}  // namespace

std::span<const EffectEntry> beatEffects() { return kEffects; }

}  // namespace kortavo::render
