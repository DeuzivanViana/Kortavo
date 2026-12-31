// Light, energy, speed and mood, for edits of any kind. Those called "Aura" shine around what a layer shows, so they are for
// people who were cut out, for texts and for pictures without a background.
#include "render/effect_tables.h"

namespace kortavo::render {
namespace {

constexpr EffectEntry kEffects[] = {
    {"aura-glow", "Aura", EffectGroup::Aura, {{{"Reach", 0.1f, 2, 0.8f}, {"Speed", 0, 4, 1}, {"Waves", 0, 1, 0.6f}}}, Color{122, 92, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 p = uv * vec2(aspect, 1.0) * 7.0;
    vec2 shift = (vec2(cloud(p + vec2(0.0, time * dial2)), cloud(p + vec2(31.0, time * dial2 * 1.3))) - 0.5) * 0.08 * dial3;
    float far = bodyAround(uv + shift / vec2(aspect, 1.0), 0.16 * dial1), near = bodyAround(uv, 0.03 * dial1);
    float glow = clamp(far * 1.1 + near * 0.9, 0.0, 1.0) * amount * (1.0 - color.a);
    vec3 light = mix(ink, vec3(1.0), clamp(near * 1.2 - 0.2, 0.0, 0.8)) * glow;
    return vec4(color.rgb + light, max(color.a, glow));
})"},
    {"aura-flame", "Flame aura", EffectGroup::Aura, {{{"Height", 0.1f, 2, 0.8f}, {"Speed", 0, 4, 1.4f}, {"Size", 0.3f, 3, 1}}}, Color{255, 120, 30}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 p = uv * vec2(aspect, 1.0) * 8.0 / dial3;
    float most = 0.0;
    for (int i = 0; i < 16; i++) {
        float up = float(i) / 15.0;
        float sway = (cloud(vec2(p.x, p.y + time * 3.0 * dial2) + up) - 0.5) * 0.12 * up;
        most = max(most, at(uv + vec2(sway / aspect, up * 0.2 * dial1)).a * (1.0 - up));
    }
    float torn = cloud(vec2(p.x * 1.6, p.y * 0.8 + time * 4.0 * dial2)), fire = smoothstep(0.25, 0.75, most * 0.9 + torn * 0.5 - 0.1) * step(0.001, most);
    fire *= amount * (1.0 - color.a);
    return vec4(color.rgb + mix(ink, vec3(1.0, 0.95, 0.75), smoothstep(0.55, 1.0, most)) * fire, max(color.a, fire));
})"},
    {"aura-volt", "Power outline", EffectGroup::Aura, {{{"Width", 0.1f, 2, 0.6f}, {"Speed", 0, 30, 12, DialKind::Number}, {"Sparks", 0, 1, 0.6f}}}, Color{90, 200, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float tick = floor(time * dial2);
    vec2 p = uv * vec2(aspect, 1.0) * 16.0 + tick * 5.0;
    vec2 jag = (vec2(cloud(p), cloud(p + 17.0)) - 0.5) * 0.09 * dial3 / vec2(aspect, 1.0);
    float outer = 0.0, reach = 0.012 * dial1 + 0.002;
    for (int i = 0; i < 20; i++) {
        float angle = float(i) * 0.314159;
        outer = max(outer, at(uv + jag + vec2(cos(angle) / aspect, sin(angle)) * reach).a);
    }
    float line = outer * (1.0 - at(uv + jag).a), halo = bodyAround(uv + jag * 0.5, 0.05 * dial1 + 0.01);
    float glow = clamp(line + halo * 0.6, 0.0, 1.0) * amount * (1.0 - color.a);
    return vec4(color.rgb + mix(ink, vec3(1.0), line * 0.8) * glow, max(color.a, glow));
})"},
    {"aura-copies", "Aura copies", EffectGroup::Aura, {{{"Copies", 1, 8, 4, DialKind::Count}, {"Spread", 0, 1, 0.3f}, {"Speed", 0, 4, 0.6f}}}, Color{255, 60, 120}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float glow = 0.0;
    for (int i = 0; i < int(dial1); i++) {
        float part = fract((float(i) + time * dial3) / dial1);
        glow = max(glow, seen(middle + (uv - middle) / (1.0 + part * dial2 * 1.5)).a * (1.0 - part));
    }
    glow *= amount * 0.8 * (1.0 - color.a);
    return vec4(color.rgb + ink * glow, max(color.a, glow));
})"},
    {"rays", "Light rays", EffectGroup::Aura, {{{"Across", -0.8f, 0.8f, 0}, {"Down", -0.8f, 0.8f, -0.35f}, {"From light", 0, 0.9f, 0.45f}}}, Color{255, 240, 210}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 sun = middle + vec2(dial1, dial2);
    vec3 sum = vec3(0.0);
    float shift = noise(uv * size + fract(time) * 61.0);
    for (int i = 0; i < 28; i++) {
        float far = (float(i) + shift) / 28.0;
        vec3 there = at(uv + (sun - uv) * far * 0.85).rgb;
        sum += there * smoothstep(dial3, min(dial3 + 0.3, 1.0), lumaOf(there)) * (1.0 - far * 0.7);
    }
    return kept(lighter(color.rgb, min(sum / 28.0 * ink * 2.4 * amount, vec3(1.0))), color.a);
})"},
    {"halation", "Halation", EffectGroup::Aura, {{{"Radius", 0.2f, 3, 1}, {"From light", 0, 0.9f, 0.5f}}}, Color{255, 70, 30}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    return kept(lighter(color.rgb, min(lumaOf(lightAround(uv, 0.06 * dial1, dial2)) * ink * 4.5 * amount, vec3(1.0))), color.a);
})"},
    {"streaks", "Light streaks", EffectGroup::Aura, {{{"Length", 0.1f, 2, 0.8f}, {"From light", 0.1f, 0.95f, 0.65f}, {"Direction", -90, 90, 0, DialKind::Angle}}}, Color{90, 150, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float sum = 0.0, shift = noise(uv * size) - 0.5;
    for (int i = -16; i <= 16; i++) {
        float far = (float(i) + shift) / 16.0;
        sum += smoothstep(dial2, min(dial2 + 0.2, 1.0), lumaOf(at(uv + towards(dial3) * far * 0.35 * dial1).rgb)) * exp(-abs(far) * 2.5);
    }
    return kept(lighter(color.rgb, min(ink * sum * 0.16 * amount, vec3(1.0))), color.a);
})"},
    {"light-trail", "Light trails", EffectGroup::Aura, {{{"Direction", -180, 180, 0, DialKind::Angle}, {"Length", 0.1f, 2, 0.8f}, {"From light", 0, 0.9f, 0.4f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 most = vec3(0.0);
    for (int i = 1; i <= 28; i++) {
        float far = float(i) / 28.0;
        vec3 there = at(uv - towards(dial1) * far * 0.3 * dial2).rgb;
        most = max(most, there * smoothstep(dial3, min(dial3 + 0.25, 1.0), lumaOf(there)) * (1.0 - far));
    }
    return kept(max(color.rgb, mix(color.rgb, lighter(color.rgb, most), amount)), color.a);
})"},
    {"haze", "Dream haze", EffectGroup::Aura, {{{"Radius", 0.2f, 3, 1}, {"Mist", 0, 1, 0.35f}}}, Color{255, 226, 238}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 soft = lightAround(uv, 0.06 * dial1, 0.0);
    vec3 dream = mix(lighter(color.rgb, soft * 0.75), ink * color.a, dial2 * 0.45);
    return kept(mix(color.rgb, dream, amount), color.a);
})"},
    {"one-color", "One color", EffectGroup::Aura, {{{"Reach", 0.02f, 0.5f, 0.12f}, {"Soft", 0, 0.4f, 0.1f}, {"Stronger", 0, 1, 0.4f}}}, Color{220, 30, 40}, R"(
vec2 hueOf(vec3 c) { return vec2(c.r - 0.5 * (c.g + c.b), 0.866025 * (c.g - c.b)); }
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 here = hueOf(color.rgb / max(color.a, 0.001)), wanted = hueOf(ink);
    float strong = length(here), off = acos(clamp(dot(here, wanted) / max(strong * length(wanted), 0.0001), -1.0, 1.0)) / 3.14159;
    float stays = (1.0 - smoothstep(dial1, dial1 + dial2 + 0.003, off)) * smoothstep(0.08, 0.2, strong);
    float gray = lumaOf(color.rgb);
    return kept(mix(color.rgb, mix(vec3(gray), mix(vec3(gray), color.rgb, 1.0 + dial3), stays), amount), color.a);
})"},
    {"steel", "Cold steel", EffectGroup::Aura, {{{"Contrast", 0, 2, 0.9f}, {"Color stays", 0, 1, 0.25f}, {"Sharp", 0, 2, 0.6f}}}, Color{120, 165, 210}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 e = 1.5 / size;
    vec3 near = (at(uv + vec2(e.x, 0.0)).rgb + at(uv - vec2(e.x, 0.0)).rgb + at(uv + vec2(0.0, e.y)).rgb + at(uv - vec2(0.0, e.y)).rgb) / 4.0;
    vec3 c = color.rgb + (color.rgb - near) * dial3 * 1.5;
    float light = lumaOf(c);
    c = mix(vec3(light), c, dial2);
    c = (c - 0.42 * color.a) * (1.0 + dial1) + 0.42 * color.a;
    c *= mix(vec3(1.0), ink / max(lumaOf(ink), 0.05), 0.45 * (1.0 - smoothstep(0.5, 1.0, light)));
    return kept(mix(color.rgb, c, amount), color.a);
})"},
    {"dark-aura", "Dark aura", EffectGroup::Aura, {{{"Shadows", 0, 1, 0.6f}, {"Smoke", 0, 1, 0.6f}, {"Speed", 0, 4, 1}}}, Color{120, 0, 24}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 p = (uv - middle) * vec2(aspect, 1.0);
    float edge = smoothstep(0.2, 0.75, length(p) + (cloud(p * 4.0 - vec2(0.0, -time * 0.5 * dial3)) - 0.5) * 0.7 * dial2);
    vec3 dark = max(color.rgb - dial1 * 0.25 * (1.0 - color.rgb), 0.0);
    float smoke = cloud(p * 5.0 + vec2(time * 0.2, time * 0.7) * dial3);
    dark = mix(dark, ink * color.a * smoke * 1.1, edge * 0.85);
    return kept(mix(color.rgb, dark, amount), color.a);
})"},
    {"burning", "Burning edges", EffectGroup::Aura, {{{"Width", 0.05f, 0.6f, 0.2f}, {"Speed", 0, 4, 1.2f}, {"Size", 0.3f, 3, 1}}}, Color{255, 110, 20}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 beside = min(uv, 1.0 - uv) * vec2(aspect, 1.0), p = uv * vec2(aspect, 1.0) * 6.0 / dial3;
    float flame = cloud(p + vec2(0.0, time * 1.8 * dial2)) + 0.4 * cloud(p * 2.3 + vec2(4.0, time * 3.1 * dial2));
    float heat = clamp((1.0 - min(beside.x, beside.y) / dial1) * 0.9 + flame - 0.75, 0.0, 1.0) * amount;
    vec3 fire = mix(ink * heat * 1.6, vec3(1.0, 0.95, 0.75), smoothstep(0.55, 1.0, heat));
    return kept(lighter(color.rgb, min(fire, vec3(1.0)) * smoothstep(0.0, 0.25, heat) * color.a), color.a);
})"},
    {"lightning", "Lightning", EffectGroup::Aura, {{{"Bolts", 1, 5, 2, DialKind::Count}, {"Speed", 1, 20, 7, DialKind::Number}, {"Light", 0, 1, 0.5f}}}, Color{150, 190, 255}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float tick = since < 0.0 ? floor(time * dial2) : count * 5.0, bright = 0.0, any = 0.0;
    for (int i = 0; i < int(dial1); i++) {
        vec2 seed = vec2(tick, float(i) * 9.0);
        float on = since < 0.0 ? step(0.45, noise(seed)) : 1.0, x = mix(0.1, 0.9, noise(seed + 3.0));
        float path = x + (cloud(vec2(uv.y * 4.0 + noise(seed) * 40.0, tick)) - 0.5) * 0.5 + (cloud(vec2(uv.y * 24.0, tick + 5.0)) - 0.5) * 0.08;
        float far = abs(uv.x - path) * aspect;
        bright += on * (smoothstep(0.004, 0.0, far) + 0.006 / (far + 0.012) * 0.6);
        any = max(any, on);
    }
    vec3 lit = color.rgb * (1.0 + any * dial3 * amount);
    float b = min(bright, 1.6) * amount;
    return kept(lighter(lit, min(mix(ink, vec3(1.0), clamp(b - 0.6, 0.0, 1.0)) * b, vec3(1.0)) * color.a), color.a);
})"},
    {"embers", "Embers", EffectGroup::Aura, {{{"Size", 0.3f, 3, 1}, {"Speed", 0, 4, 1}, {"Wind", -3, 3, 0.4f}}}, Color{255, 140, 40}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float light = 0.0;
    for (int layer = 1; layer <= 4; layer++) {
        float n = float(layer), cells = (3.5 + n * 2.5) / sqrt(dial1);
        vec2 p = uv * vec2(aspect, 1.0) * cells;
        p += vec2(sin(time * 0.9 + p.y * 0.8 + n) * 0.35 - time * dial3 * 0.5, time * dial2 * (1.0 + 0.4 * n));
        vec2 cell = floor(p), spot_ = 0.25 + 0.5 * vec2(noise(cell + n), noise(cell + n * 7.0));
        float glow = 0.5 + 0.5 * sin(time * 7.0 + noise(cell) * 30.0), far = distance(fract(p), spot_);
        light += (1.6 * smoothstep(0.08, 0.02, far) + 0.45 * smoothstep(0.25, 0.0, far)) * step(0.45, noise(cell * 1.7 + n)) * glow;
    }
    light *= amount * (0.35 + 0.65 * uv.y);
    return kept(lighter(color.rgb, min(mix(ink, vec3(1.0, 0.95, 0.8), clamp(light - 0.6, 0.0, 1.0)) * light, vec3(1.0)) * color.a), color.a);
})"},
    {"handheld", "Handheld", EffectGroup::Aura, {{{"Speed", 0.1f, 4, 1, DialKind::Number}, {"Turn", 0, 1, 0.4f}}}, std::nullopt, R"(
float slowly(float t, float which) { return mix(noise(vec2(floor(t), which)), noise(vec2(floor(t) + 1.0, which)), smoothstep(0.0, 1.0, fract(t))) - 0.5; }
float hand(float which) { return slowly(time * dial1, which) + 0.35 * slowly(time * dial1 * 3.3, which + 10.0); }
vec4 effect(vec2 uv) {
    float room = 1.0 - amount * (0.08 + 0.08 * dial2);
    return at(turned(0.5 + (uv - 0.5) * room, hand(3.0) * 0.08 * dial2 * amount) + vec2(hand(1.0) / aspect, hand(2.0)) * 0.05 * amount);
})"},
    {"push-in", "Slow push", EffectGroup::Aura, {{{"In a second", -0.2f, 0.2f, 0.04f}, {"Across", -0.5f, 0.5f, 0}, {"Down", -0.5f, 0.5f, 0}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float zoom = dial1 >= 0.0 ? exp(-dial1 * time * amount) : min(exp(-0.4 * amount) * exp(-dial1 * time * amount), 1.0);
    vec2 aim = clamp(vec2(0.5) + vec2(dial2, dial3), 0.0, 1.0);
    return at(aim + (uv - aim) * zoom);
})"},
    {"prism", "Prism", EffectGroup::Aura, {{{"Faces", 3, 8, 5, DialKind::Count}, {"Clear middle", 0, 0.8f, 0.25f}, {"Speed", -2, 2, 0.15f, DialKind::Number}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv), sum = vec4(0.0);
    vec2 p = (uv - middle) * vec2(aspect, 1.0);
    for (int i = 0; i < int(dial1); i++) {
        float angle = 6.283185 * float(i) / dial1 + time * dial3;
        vec2 shift = vec2(cos(angle) / aspect, sin(angle)) * 0.16 * amount;
        vec3 hue = 0.5 + 0.5 * cos(angle + vec3(0.0, 2.094, 4.189));
        vec4 there = at(uv + shift);
        sum += vec4(there.rgb * mix(vec3(1.0), hue * 1.6, 0.6), there.a);
    }
    sum /= dial1;
    return mix(color, kept(sum.rgb * 1.15, sum.a), smoothstep(dial2 * 0.6, dial2 * 0.6 + 0.3, length(p)) * min(amount * 1.6, 1.0));
})"},
    {"hyper", "Hyper speed", EffectGroup::Aura, {{{"Clear middle", 0, 0.8f, 0.2f}, {"Colors", 0, 1, 0.5f}, {"Trembles", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 way = uv - middle;
    float r = length(way * vec2(aspect, 1.0)), out_ = smoothstep(dial1 * 0.6, dial1 * 0.6 + 0.55, r) * amount, shift = noise(uv * size);
    vec2 jump = (vec2(noise(vec2(floor(time * 24.0), 1.0)), noise(vec2(floor(time * 24.0), 2.0))) - 0.5) * 0.02 * dial3 * amount;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 16; i++) {
        float zoom = 1.0 - out_ * 0.45 * (float(i) + shift) / 16.0, more = out_ * dial2 * 0.04;
        vec4 here = at(middle + way * zoom + jump);
        sum += vec4(at(middle + way * (zoom - more) + jump).r, here.g, at(middle + way * (zoom + more) + jump).b, here.a);
    }
    return kept(sum.rgb / 16.0, sum.a / 16.0);
})"},
};

}  // namespace

std::span<const EffectEntry> auraEffects() { return kEffects; }

}  // namespace kortavo::render
