// Broken signals, tapes and screens.
#include "render/effect_tables.h"

namespace kortavo::render {
namespace {

using timeline::Rhythm;

constexpr EffectEntry kEffects[] = {
    {"hit-glitch", "Glitch hit", EffectGroup::Glitch, {{{"Blocks", 2, 40, 12, DialKind::Count}, {"Colors", 0, 1, 0.6f}, {"Speed", 4, 40, 20, DialKind::Number}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float tick = floor(time * dial3);
    vec2 cell = floor(uv * vec2(dial1 * 0.5, dial1 * 1.6));
    float hit = step(1.0 - amount * 0.6, noise(cell + tick * 3.0));
    vec2 push = (vec2(noise(cell + tick), noise(cell + tick + 40.0)) - 0.5) * vec2(0.4, 0.08) * hit * amount;
    return apart(uv + push, vec2((0.02 + 0.05 * hit) * dial2 * amount, 0.0));
})", Rhythm::Marks},
    {"crt", "CRT tube", EffectGroup::Glitch, {{{"Bend", 0, 3, 1}, {"Lines", 0, 1, 0.7f}, {"Glow", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 p = (uv - 0.5) * 2.0;
    p *= 1.0 + dot(p.yx, p.yx) * vec2(0.035, 0.05) * dial1 * amount;
    vec2 q = 0.5 + p * 0.5, beside = min(q, 1.0 - q);
    float inside = smoothstep(0.0, 0.006, min(beside.x * aspect, beside.y));
    vec4 color = apart(q, vec2(0.0012 * amount, 0.0));
    vec3 c = lighter(color.rgb, lightAround(q, 0.03, 0.35) * dial3);
    float rows = 240.0, row = 0.5 + 0.5 * cos((q.y * rows - floor(time * 30.0) * 0.5) * 6.28319), column = mod(floor(q.x * rows * aspect * 1.5), 3.0);
    vec3 dots_ = vec3(column == 0.0, column == 1.0, column == 2.0) * 0.75 + 0.75;
    c *= mix(vec3(1.0), dots_ * (0.6 + 0.6 * row), dial2);
    c *= (0.97 + 0.03 * sin(time * 50.0)) * mix(1.0, pow(clamp(16.0 * q.x * q.y * beside.x / max(q.x, 0.001) * beside.y / max(q.y, 0.001) * 4.0, 0.0, 1.0), 0.18), 0.8);
    return mix(at(uv), kept(c, color.a) * inside + vec4(0.0, 0.0, 0.0, color.a * (1.0 - inside)), amount);
})"},
    {"terminal", "Green terminal", EffectGroup::Glitch, {{{"Lines", 0, 1, 0.7f}, {"Contrast", 0, 2, 0.6f}, {"Glow", 0, 1, 0.5f}}}, Color{70, 255, 120}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float light = lumaOf(color.rgb) + lumaOf(lightAround(uv, 0.025, 0.3)) * dial3;
    light = clamp((light - 0.4) * (1.0 + dial2) + 0.4, 0.0, 1.2) * (1.0 - dial1 * 0.55 * (0.5 + 0.5 * sin(uv.y * 1500.0)));
    float beam = smoothstep(0.12, 0.0, fract(uv.y - time * 0.35)) * 0.12;
    return kept(mix(color.rgb, (ink * (light + beam) + max(light - 0.85, 0.0)) * color.a, amount), color.a);
})"},
    {"tube-off", "Switches off", EffectGroup::Glitch, {{{"Light", 0, 1, 0.7f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float flat_ = smoothstep(0.0, 0.85, amount), narrow = smoothstep(0.75, 1.0, amount);
    vec2 open_ = vec2(1.0 - narrow, max(1.0 - flat_, 0.006 * (1.0 - narrow) + 0.0001)), p = (uv - 0.5) / max(open_, vec2(0.0001)) + 0.5;
    vec4 color = at(clamp(p, 0.0, 1.0));
    float inside = step(abs(p.x - 0.5), 0.5) * step(abs(p.y - 0.5), 0.5) * (1.0 - step(0.999, amount)), whole = at(uv).a;
    return kept(mix(color.rgb, vec3(color.a), flat_ * dial1) * inside, whole);
})"},
    {"roll-bar", "Rolling bar", EffectGroup::Glitch, {{{"Speed", -2, 2, 0.4f, DialKind::Number}, {"Width", 0.05f, 0.8f, 0.3f}, {"Bend", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float place = fract(uv.y - time * dial1), bar = smoothstep(0.0, dial2 * 0.5, place) * smoothstep(dial2, dial2 * 0.5, place);
    vec4 color = at(uv + vec2(bar * bar * 0.05 * dial3 * amount, 0.0));
    return kept(color.rgb * (1.0 + (bar * 0.7 - 0.2) * amount), color.a);
})"},
    {"tracking", "Bad tracking", EffectGroup::Glitch, {{{"Bands", 1, 6, 2, DialKind::Count}, {"Speed", 0, 4, 1}, {"Noise", 0, 1, 0.7f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float bad = 0.0, row = floor(uv.y * 270.0), tick = floor(time * 25.0);
    for (int i = 0; i < int(dial1); i++) {
        float n = float(i), place = fract(noise(vec2(n, 4.0)) + time * dial2 * (0.07 + 0.09 * noise(vec2(n, 8.0))));
        bad = max(bad, smoothstep(0.05, 0.0, abs(uv.y - place)));
    }
    float tear = (noise(vec2(row, tick)) - 0.5) * 0.12 * bad * amount;
    vec4 color = apart(uv + vec2(tear, 0.0), vec2(0.004 * amount, 0.0));
    float white = step(0.8, noise(vec2(floor(uv.x * 90.0 + noise(vec2(row, tick + 2.0)) * 50.0), row + tick * 7.0))) * bad * dial3 * amount;
    return kept(mix(color.rgb, vec3(0.9) * color.a, white), color.a);
})"},
    {"tape-foot", "Tape foot", EffectGroup::Glitch, {{{"Height", 0.02f, 0.4f, 0.1f}, {"Shift", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float in_ = smoothstep(1.0 - dial1, 1.0, uv.y), row = floor(uv.y * 270.0), tick = floor(time * 25.0);
    float push = (in_ * 0.35 * dial2 + (noise(vec2(row, tick)) - 0.5) * 0.12 * step(0.001, in_)) * amount;
    vec4 color = at(vec2(fract(uv.x + push), uv.y));
    float snow = noise(vec2(floor(uv.x * 200.0), row) + tick * 3.0) * in_;
    return kept(mix(color.rgb, vec3(snow) * color.a, in_ * 0.55 * amount), color.a);
})"},
    {"color-bleed", "Color bleed", EffectGroup::Glitch, {{{"Length", 0, 1, 0.4f}, {"Stronger", 0, 1, 0.4f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 late = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 20; i++) {
        float weight = 1.0 - float(i) / 20.0;
        late += at(uv - vec2(float(i) / 20.0 * 0.12 * dial1, 0.002)).rgb * weight;
        total += weight;
    }
    late /= total;
    vec3 tone = (late - lumaOf(late)) * (1.0 + dial2 * 1.5);
    return kept(mix(color.rgb, lumaOf(color.rgb) + tone, amount), color.a);
})"},
    {"static", "TV static", EffectGroup::Glitch, {{{"Grain", 1, 8, 2.5f, DialKind::Number}, {"Colored", 0, 1, 0}, {"Comes in bursts", 0, 1, 0}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 cell = floor(uv * vec2(aspect, 1.0) * 1080.0 / dial1) + floor(time * 30.0) * vec2(17.0, 31.0);
    vec3 snow = mix(vec3(noise(cell)), vec3(noise(cell), noise(cell + 7.0), noise(cell + 19.0)), dial2);
    float much = amount * mix(1.0, smoothstep(0.45, 0.8, noise(vec2(floor(time * 9.0), 3.0))), dial3);
    return kept(mix(color.rgb, snow * color.a, much * 0.85), color.a);
})"},
    {"no-signal", "No signal", EffectGroup::Glitch, {{{"Torn", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    float tick = floor(time * 10.0), row = floor(uv.y * 14.0), bar = floor(uv.x * 7.0);
    float shows = mix(1.0, step(0.35, noise(vec2(row, tick))), dial1);
    vec3 test = vec3(mod(bar, 2.0) < 1.0, bar < 4.0, mod(floor(bar / 2.0), 2.0) < 1.0) * 0.75;
    if (uv.y > 0.78) test = vec3(noise(floor(uv * size / 3.0) + tick));
    return kept(mix(color.rgb, test * color.a, shows * amount), color.a);
})"},
    {"interlaced", "Interlaced", EffectGroup::Glitch, {{{"Lines", 60, 540, 240, DialKind::Count}, {"Apart", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float odd = mod(floor(uv.y * dial1), 2.0) * 2.0 - 1.0;
    float push = odd * (0.6 + 0.4 * sin(time * 9.0)) * 0.03 * dial2 * amount;
    vec4 color = at(uv + vec2(push, 0.0));
    return kept(color.rgb * (1.0 - amount * 0.3 * step(0.0, odd * (mod(floor(time * 30.0), 2.0) * 2.0 - 1.0))), color.a);
})"},
    {"sync-lost", "Sync lost", EffectGroup::Glitch, {{{"Speed", -3, 3, 0.8f, DialKind::Number}, {"Skew", 0, 1, 0.25f}, {"Catches itself", 0, 1, 0.6f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float t = time * dial1, roll = mix(fract(t), smoothstep(0.55, 1.0, fract(t)), dial3) * amount;
    float y = uv.y + roll, seam = abs(fract(y + 0.5) - 0.5);
    float skew = (fract(y) - 0.5) * dial2 * 0.5 * sin(3.14159 * clamp(roll, 0.0, 1.0));
    vec4 color = at(vec2(fract(uv.x + skew), fract(y)));
    return kept(color.rgb * mix(1.0, smoothstep(0.015, 0.03, seam), step(0.0005, roll)), color.a);
})"},
    {"torn", "Torn lines", EffectGroup::Glitch, {{{"Tears", 1, 60, 14, DialKind::Number}, {"Speed", 0, 4, 1}, {"Colors", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float wave = cloud(vec2(uv.y * dial1, time * 2.0 * dial2)) - 0.5, sharp = pow(abs(wave) * 2.0, 2.0) * sign(wave);
    vec2 push = vec2(sharp * 0.5 * amount, 0.0);
    return apart(uv + push, push * dial3 * 0.25 + vec2(0.002 * dial3 * amount, 0.0));
})"},
    {"mosh", "Data mosh", EffectGroup::Glitch, {{{"Blocks", 8, 80, 30, DialKind::Count}, {"Speed", 0, 3, 0.5f}, {"Drags", 0, 1, 0.6f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 cells = vec2(floor(dial1 * aspect) + 1.0, dial1), cell = floor(uv * cells), p = cell / 9.0;
    vec2 way = vec2(cloud(p + time * 0.4 * dial2), cloud(p + 23.0 - time * 0.3 * dial2)) - 0.5;
    float stuck = smoothstep(0.42, 0.6, cloud(p * 0.7 + 50.0 + time * 0.25 * dial2));
    vec2 there = uv - way * 0.5 * stuck * amount;
    vec4 color = at(there), old = at((floor(there * cells) + 0.5) / cells);
    return mix(color, mix(color, old, 0.65), stuck * dial3 * amount);
})"},
    {"broken-blocks", "Broken blocks", EffectGroup::Glitch, {{{"Blocks", 3, 60, 14, DialKind::Count}, {"Speed", 0.5f, 30, 8, DialKind::Number}, {"Flat color", 0, 1, 0.3f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float tick = floor(time * dial2);
    vec2 cell = floor(uv * vec2(dial1 * aspect, dial1)), big = floor(uv * vec2(dial1 * aspect, dial1) / vec2(5.0, 2.0));
    float hit = step(1.0 - amount * 0.5, noise(big + tick)) * step(0.35, noise(cell + tick * 2.0));
    vec2 from_ = uv + (vec2(noise(big + tick + 5.0), noise(big + tick + 9.0)) - 0.5) * 0.6 * hit;
    vec4 color = at(from_);
    vec3 plain = vec3(noise(cell + tick), noise(cell + tick + 3.0), noise(cell + tick + 6.0));
    return kept(mix(color.rgb, plain * color.a, hit * step(1.0 - dial3, noise(cell + tick + 12.0))), color.a);
})"},
    {"melt", "Pixel sort", EffectGroup::Glitch, {{{"Length", 0.05f, 1, 0.4f}, {"From light", 0, 0.95f, 0.45f}, {"Direction", -180, 180, 90, DialKind::Angle}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 way = towards(dial3), across = vec2(-way.y / aspect, way.x * aspect);
    float lane = floor(dot(uv * vec2(aspect, 1.0), normalize(across * vec2(aspect, 1.0))) * 360.0), reach = dial1 * 0.6 * amount * (0.3 + 0.7 * noise(vec2(lane, 1.0)));
    vec4 best = color;
    for (int i = 1; i <= 28; i++) {
        float far = float(i) / 28.0;
        vec4 there = at(uv - way * reach * far);
        float light = lumaOf(there.rgb);
        if (light > dial2 && light * (1.0 - far * 0.35) > lumaOf(best.rgb)) best = there;
    }
    return best;
})"},
    {"stretch", "Pixel stretch", EffectGroup::Glitch, {{{"Place", 0, 1, 0.55f}, {"Direction", -180, 180, 0, DialKind::Angle}, {"Wobble", 0, 1, 0.15f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 way = vec2(cos(radians(dial2)), sin(radians(dial2))), q = (uv - 0.5) * vec2(aspect, 1.0);
    float half_ = 0.5 * (abs(way.x) * aspect + abs(way.y)), wobble = (cloud(vec2(dot(q, vec2(-way.y, way.x)) * 20.0, time)) - 0.5) * dial3 * 0.3;
    float over_ = max(dot(q, way) - (dial1 * 2.0 - 1.0) * half_ - wobble, 0.0);
    return at(uv - way * over_ / vec2(aspect, 1.0) * amount);
})"},
    {"console", "8 bit", EffectGroup::Glitch, {{{"Rows", 40, 360, 144, DialKind::Count}, {"Steps", 2, 8, 4, DialKind::Count}, {"Dots", 0, 1, 0.7f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 cells = vec2(floor(dial1 * aspect), dial1), cell = floor(uv * cells), odd = mod(cell, 2.0), pair = mod(floor(cell / 2.0), 2.0);
    vec4 color = at((cell + 0.5) / cells);
    float fine = (odd.x == odd.y ? (odd.x < 0.5 ? 0.0 : 1.0) : (odd.x > 0.5 ? 2.0 : 3.0)) * 4.0 + (pair.x == pair.y ? (pair.x < 0.5 ? 0.0 : 1.0) : (pair.x > 0.5 ? 2.0 : 3.0));
    vec3 few = floor(color.rgb / max(color.a, 0.001) * (dial2 - 1.0) + 0.5 + ((fine + 0.5) / 16.0 - 0.5) * dial3) / (dial2 - 1.0);
    return mix(at(uv), kept(few * color.a, color.a), amount);
})"},
    {"dither", "Two-color dots", EffectGroup::Glitch, {{{"Rows", 80, 540, 270, DialKind::Count}, {"Contrast", 0, 2, 0.5f}, {"Dark part", 0, 1, 0.08f}}}, Color{235, 240, 220}, R"(
vec4 effect(vec2 uv) {
    vec2 cells = vec2(floor(dial1 * aspect), dial1), cell = floor(uv * cells), odd = mod(cell, 2.0), pair = mod(floor(cell / 2.0), 2.0);
    vec4 color = at((cell + 0.5) / cells);
    float fine = (odd.x == odd.y ? (odd.x < 0.5 ? 0.0 : 1.0) : (odd.x > 0.5 ? 2.0 : 3.0)) * 4.0 + (pair.x == pair.y ? (pair.x < 0.5 ? 0.0 : 1.0) : (pair.x > 0.5 ? 2.0 : 3.0));
    float light = (lumaOf(color.rgb) / max(color.a, 0.001) - 0.5) * (1.0 + dial2) + 0.5;
    return mix(at(uv), vec4(ink * mix(dial3, 1.0, step((fine + 0.5) / 16.0, light)) * color.a, color.a), amount);
})"},
    {"rgb-waves", "Color waves", EffectGroup::Glitch, {{{"Waves", 1, 40, 9, DialKind::Number}, {"Speed", 0, 8, 2}, {"Upright", 0, 1, 0}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float along = dial3 > 0.5 ? uv.x : uv.y;
    vec3 wave = sin(along * dial1 * 3.0 + time * dial2 + vec3(0.0, 2.094, 4.189)) * 0.035 * amount;
    vec2 way = dial3 > 0.5 ? vec2(0.0, 1.0) : vec2(1.0, 0.0);
    vec4 a = at(uv + way * wave.r), b = at(uv + way * wave.g), c = at(uv + way * wave.b);
    return vec4(a.r, b.g, c.b, max(a.a, max(b.a, c.a)));
})"},
    {"slits", "Slit scan", EffectGroup::Glitch, {{{"Slits", 4, 120, 36, DialKind::Count}, {"Speed", 0, 6, 1.5f}, {"Upright", 0, 1, 1}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float along = dial3 > 0.5 ? uv.x : uv.y, slit = floor(along * dial1);
    float push = sin(slit * 0.45 + time * dial2) * 0.12 * amount * (0.5 + noise(vec2(slit, 2.0)));
    return at(uv + (dial3 > 0.5 ? vec2(0.0, push) : vec2(push, 0.0)));
})"},
    {"hologram", "Hologram", EffectGroup::Glitch, {{{"Lines", 40, 400, 160, DialKind::Count}, {"Trembles", 0, 1, 0.4f}, {"See-through", 0, 1, 0.35f}}}, Color{70, 200, 255}, R"(
vec4 effect(vec2 uv) {
    float tick = floor(time * 12.0), jump = step(0.86, noise(vec2(floor(uv.y * 18.0), tick))) * (noise(vec2(tick, 3.0)) - 0.5) * 0.12 * dial2 * amount;
    vec4 whole = at(uv), color = apart(uv + vec2(jump, 0.0), vec2(0.004 * amount, 0.0));
    float light = lumaOf(color.rgb), line = 0.65 + 0.35 * sin((uv.y * dial1 - time * 4.0) * 6.28319), beam = smoothstep(0.1, 0.0, abs(fract(uv.y + time * 0.2) - 0.5));
    float a = color.a * (1.0 - dial3 * (0.4 + 0.6 * (1.0 - light)));
    vec3 shine = ink * (light * 1.25 + 0.12 + beam * 0.35) * line * (0.92 + 0.08 * noise(vec2(tick, 9.0)));
    return mix(whole, kept(shine * a, a), amount);
})"},
    {"code-rain", "Code rain", EffectGroup::Glitch, {{{"Size", 0.4f, 3, 1}, {"Speed", 0, 4, 1}, {"Picture", 0, 1, 0.3f}}}, Color{60, 255, 110}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 cells = vec2(floor(46.0 * aspect / dial1), floor(34.0 / dial1)) + 1.0, p = uv * cells, cell = floor(p), inside = fract(p);
    float fall = fract(noise(vec2(cell.x, 5.0)) + time * dial2 * (0.12 + 0.25 * noise(vec2(cell.x, 9.0))) - cell.y / cells.y * 0.8);
    float tail = pow(fall, 5.0), letter = floor(time * (1.0 + 5.0 * noise(cell)));
    vec2 dot_ = floor(inside * vec2(5.0, 7.0));
    float on = step(0.5, noise(dot_ + cell * 7.0 + letter * 13.0)) * step(0.5, dot_.x + 0.5) * step(dot_.x, 3.5) * step(0.5, dot_.y) * step(dot_.y, 5.5);
    float seen_ = (tail + lumaOf(at((cell + 0.5) / cells).rgb) * 0.8 * dial3) * on;
    vec3 rain = mix(ink, vec3(0.9, 1.0, 0.92), smoothstep(0.93, 1.0, fall)) * min(seen_, 1.0) + color.rgb * dial3 * 0.35;
    return kept(mix(color.rgb, rain * color.a, amount), color.a);
})"},
    {"letters", "Made of signs", EffectGroup::Glitch, {{{"Rows", 20, 140, 60, DialKind::Count}, {"Own colors", 0, 1, 0.6f}}}, Color{230, 235, 230}, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 cells = vec2(floor(dial1 * aspect * 1.4), dial1), cell = floor(uv * cells), p = abs(fract(uv * cells) - 0.5);
    vec4 there = at((cell + 0.5) / cells);
    float light = lumaOf(there.rgb) / max(there.a, 0.001), across = step(p.y, 0.09) * step(p.x, 0.36), down = step(p.x, 0.1) * step(p.y, 0.36);
    float slope = step(abs(p.x - p.y), 0.09) * step(p.x, 0.36), sign_ = 0.0;
    if (light > 0.12) sign_ = step(length(p), 0.12);
    if (light > 0.27) sign_ = across;
    if (light > 0.42) sign_ = max(across, down);
    if (light > 0.57) sign_ = slope;
    if (light > 0.71) sign_ = max(slope, max(across, down));
    if (light > 0.86) sign_ = step(max(p.x, p.y), 0.4);
    vec3 paint = mix(ink, min(there.rgb / max(there.a, 0.001) * 1.4, vec3(1.0)), dial2);
    return kept(mix(color.rgb, paint * sign_ * color.a, amount), color.a);
})"},
    {"watched", "Security camera", EffectGroup::Glitch, {{{"Grain", 0, 2, 0.8f}, {"Drops out", 0, 1, 0.4f}, {"Bend", 0, 2, 0.8f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 p = uv - 0.5;
    p *= 1.0 + dot(p, p) * 0.35 * dial3 * amount - 0.12 * dial3 * amount;
    float tick = floor(time * 8.0), lost = step(1.0 - dial2 * 0.12, noise(vec2(tick, 6.0)));
    vec2 q = 0.5 + p + vec2(lost * (noise(vec2(floor(uv.y * 30.0), tick)) - 0.5) * 0.2, 0.0) * amount;
    q = mix(q, (floor(q * vec2(aspect, 1.0) * 240.0) + 0.5) / 240.0 / vec2(aspect, 1.0), 0.8 * step(0.01, amount));
    vec4 color = at(q);
    float light = lumaOf(color.rgb) * 1.15 + (noise(floor(uv * size / 2.0) + floor(time * 24.0) * 7.0) - 0.5) * 0.3 * dial1;
    light *= (0.9 + 0.1 * sin(uv.y * 900.0)) * (1.0 - 0.9 * dot(p, p));
    return kept(mix(color.rgb, light * vec3(0.92, 1.0, 0.95) * color.a, amount), color.a);
})"},
    {"squeezed", "Over compressed", EffectGroup::Glitch, {{{"Blocks", 16, 160, 60, DialKind::Count}, {"Steps", 2, 16, 6, DialKind::Count}, {"Ringing", 0, 2, 0.8f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec2 cells = vec2(dial1 * aspect, dial1), cell = floor(uv * cells), inside = fract(uv * cells);
    vec4 mean = (at((cell + 0.25) / cells) + at((cell + 0.75) / cells) + at((cell + vec2(0.25, 0.75)) / cells) + at((cell + vec2(0.75, 0.25)) / cells)) / 4.0;
    float light = lumaOf(color.rgb) - lumaOf(mean.rgb), ring = cos(inside.x * 18.85) * cos(inside.y * 12.57) * abs(light) * dial3;
    vec3 rough = floor((mean.rgb + light * 0.6 + ring) * dial2 + 0.5) / dial2;
    vec3 tone = floor((mean.rgb - lumaOf(mean.rgb)) * dial2 * 0.7 + 0.5) / (dial2 * 0.7);
    return kept(mix(color.rgb, vec3(lumaOf(rough)) + tone, amount), color.a);
})"},
    {"jitter", "Frame jitter", EffectGroup::Glitch, {{{"Speed", 1, 30, 9, DialKind::Number}, {"Size", 0, 1, 0.4f}, {"How often", 0, 1, 0.5f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float tick = floor(time * dial1), on = step(1.0 - dial3, noise(vec2(tick, 11.0))) * amount;
    vec2 jump = (vec2(noise(vec2(tick, 1.0)), noise(vec2(tick, 2.0))) - 0.5) * 0.16 * on;
    float zoom = 1.0 - on * (0.16 + dial2 * 0.5 * noise(vec2(tick, 3.0)));
    return at(0.5 + (uv - 0.5) * zoom + jump * vec2(1.0, 0.6));
})"},
    {"ghosts", "Ghost signal", EffectGroup::Glitch, {{{"Ghosts", 1, 6, 3, DialKind::Count}, {"Apart", 0, 1, 0.3f}, {"Direction", -180, 180, 0, DialKind::Angle}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec4 color = at(uv);
    vec3 c = color.rgb;
    for (int i = 1; i <= int(dial1); i++) {
        float n = float(i), sway = 1.0 + 0.12 * sin(time * 1.7 + n);
        vec3 there = at(uv - towards(dial3) * n * dial2 * 0.18 * sway).rgb;
        c = mod(n, 2.0) > 0.5 ? lighter(c, there * 0.5 * amount / n) : c - there * 0.25 * amount / n * c;
    }
    return kept(c, color.a);
})"},
    {"swapped", "Swapped colors", EffectGroup::Glitch, {{{"Bands", 2, 40, 10, DialKind::Count}, {"Speed", 0.5f, 30, 7, DialKind::Number}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    float tick = floor(time * dial2), band = floor(uv.y * dial1), which = noise(vec2(band, tick)), hit = step(1.0 - amount * 0.7, noise(vec2(band, tick + 5.0)));
    vec4 color = at(uv + vec2((which - 0.5) * 0.15 * hit, 0.0));
    vec3 other = which < 0.25 ? color.gbr : which < 0.5 ? color.brg : which < 0.75 ? color.a - color.rgb : color.bgr;
    return kept(mix(color.rgb, other, hit), color.a);
})"},
    {"led-wall", "LED wall", EffectGroup::Glitch, {{{"Rows", 30, 240, 90, DialKind::Count}, {"Gap", 0, 0.8f, 0.3f}, {"Light", 0.5f, 3, 1.6f}}}, std::nullopt, R"(
vec4 effect(vec2 uv) {
    vec2 cells = vec2(floor(dial1 * aspect), dial1), cell = floor(uv * cells), p = fract(uv * cells);
    vec4 color = at((cell + 0.5) / cells);
    float third = floor(p.x * 3.0), round_ = smoothstep(0.5, 0.35, length(vec2(fract(p.x * 3.0) - 0.5, (p.y - 0.5) * 0.9)) + dial2 * 0.25);
    vec3 lamp = vec3(third == 0.0, third == 1.0, third == 2.0) * 2.0 + 0.25;
    return mix(at(uv), kept(color.rgb * lamp * round_ * dial3, color.a), amount);
})"},
};

}  // namespace

std::span<const EffectEntry> glitchEffects() { return kEffects; }

}  // namespace kortavo::render
