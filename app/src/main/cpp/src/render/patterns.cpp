#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

constexpr std::string_view kGroups[] = {"Lines", "Shapes", "Colors", "Light"};  // as PatternGroup

constexpr PatternEntry kPatterns[] = {
    // ---------------------------------------------------------------- lines
    {"mesh", "Grid", PatternGroup::Lines, {{{"Cells", 2, 40, 12, DialKind::Count}, {"Strong lines", 0, 8, 4, DialKind::Count}, {"Points", 0, 1, 0}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1;
    float thin = max(grating(q.x), grating(q.y)), every = floor(dial2 + 0.5);
    float drawn = every < 1.0 ? thin : max(thin * 0.5, max(grating(q.x / every), grating(q.y / every)));
    if (dial3 > 0.0) drawn = max(drawn, filled((length(fract(q - 0.5) - 0.5) - 0.2 * dial3) / grown / dial1));
    return mix(first, ink(p), drawn);
})"},
    {"triangles", "Triangles", PatternGroup::Lines, {{{"Cells", 2, 24, 8, DialKind::Count}, {"Lit", 0, 1, 0.4f}, {"Speed", 0, 3, 0.7f, DialKind::Number}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1;
    vec3 h = vec3(q.y, dot(q, vec2(0.8660254, 0.5)), dot(q, vec2(-0.8660254, 0.5))) / 0.8660254, n = floor(h);
    float light = blink(vec2(n.x * 3.1 + n.y, n.z + 40.0), dial3);
    vec3 ground = mix(first, ink(p), dial2 * light * light * 0.8);
    return mix(ground, ink(p), max(grating(h.x), max(grating(h.y), grating(h.z))));
})"},
    {"hexagons", "Hexagons", PatternGroup::Lines, {{{"Cells", 2, 24, 8, DialKind::Count}, {"Lit", 0, 1, 0.4f}, {"Gap", 0, 0.4f, 0}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    const vec2 s = vec2(1.0, 1.7320508);
    vec2 p = plane(uv), q = p * dial1, a = floor(q / s) + 0.5, b = floor(q / s - 0.5) + 1.0;
    vec2 u = q - a * s, v = q - b * s, at = dot(u, u) < dot(v, v) ? u : v, name = dot(u, u) < dot(v, v) ? a : b;
    vec2 k = abs(at);
    float edge = (0.5 - max(dot(k, s * 0.5), k.x) - dial3 * 0.5) / dial1 / grown, light = blink(name, 0.6);
    vec3 c = mix(first, ink(p), dial2 * light * light * clamp(edge * size.y + 0.5, 0.0, 1.0));
    return mix(c, ink(p), stroke(edge));
})"},
    {"rings", "Rings", PatternGroup::Lines, {{{"Rings", 2, 40, 12, DialKind::Count}, {"Arms", 0, 8, 0, DialKind::Count}, {"Speed", -2, 2, 0.4f, DialKind::Number}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float x = length(p) * dial1 + floor(dial2 + 0.5) * atan(p.y, p.x) / kRound - time * dial3;
    return mix(first, ink(p), grating(x));
})"},
    {"contours", "Contours", PatternGroup::Lines, {{{"Size", 0.5f, 6, 1.7f, DialKind::Number}, {"Lines", 3, 40, 16, DialKind::Count}, {"Relief", 0, 1, 0.25f}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    // All lines are alike, and each has one color all along: that of its height.
    vec2 p = plane(uv), q = p * dial1;
    q = 0.9 * q + vec2(time * 0.03, -time * 0.025) + 0.3 * vec2(swell(q * 0.5 + time * 0.06), swell(q * 0.5 + 23.4 - time * 0.05));
    float height = 0.5 + 0.9 * swell(q) + 0.3 * swell(spun(q, 0.6) * 2.03 + 17.1 - time * 0.02);
    // Where it is flat, at the very top of a hill, a line would be a blot: rings come and go softly there.
    float far = steepness(height) / grown / (dial1 * dial1 * 3.0);
    return mix(mix(first, second, dial3 * smoothstep(0.25, 0.8, height)), mix(second, third, smoothstep(0.4, 0.75, height)), grating(height * dial2) * smoothstep(0.003, 0.01, far));
})"},
    {"ridges", "Ridges", PatternGroup::Lines, {{{"Lines", 10, 60, 28, DialKind::Count}, {"Height", 0, 1, 0.5f}, {"Peaks", 1, 12, 5, DialKind::Number}}}, true, true, R"(
float ridge(float x, float n) {
    float tall = soft(vec2(x * dial3 + n * 5.7, n * 0.37 + time * 0.35));
    return tall * tall * exp(-x * x * 5.0);
}
vec3 pattern(vec2 uv) {
    // Each line hides what lies behind it. Those farther down than ten lines cannot reach up to here.
    vec2 p = plane(uv);
    float apart = 1.0 / dial1, tallest = min(dial2 * 0.45, 9.0 * apart), from = floor(p.y / apart);
    vec3 c = first;
    for (int i = 0; i < 11; i++) {
        float n = from + float(i), height = ridge(p.x, n) * tallest;
        float slope = (ridge(p.x + 0.004, n) * tallest - height) / 0.004;
        float far = (p.y - n * apart + height) / sqrt(1.0 + slope * slope) / grown;
        c = mix(c, first, clamp(far * size.y + 0.5, 0.0, 1.0));
        c = mix(c, mix(second, third, clamp(height / (tallest + 0.001) * 1.5, 0.0, 1.0)), stroke(far));
    }
    return c;
})"},
    {"web", "Web", PatternGroup::Lines, {{{"Rings", 2, 24, 9, DialKind::Count}, {"Spokes", 3, 36, 14, DialKind::Count}, {"Sag", 0, 1, 0.5f}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float r = length(p), spokes = floor(dial2 + 0.5), a = atan(p.y, p.x) / kRound * spokes, side = abs(fract(a) - 0.5) * 2.0;
    float x = r * dial1 * (1.0 + dial3 * 0.3 * (1.0 - side * side));
    float spoke = stroke((0.5 - side * 0.5) / spokes * kRound * r / grown);
    return mix(first, ink(p), max(grating(x), spoke));
})"},
    {"tunnel", "Tunnel", PatternGroup::Lines, {{{"Rings", 2, 24, 9, DialKind::Count}, {"Spokes", 3, 36, 16, DialKind::Count}, {"Twist", -3, 3, 0.6f, DialKind::Number}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float r = max(length(p), 0.001), depth = log(r) * 0.25;
    float drawn = max(grating(depth * dial1 * 1.6 - time * 0.7), grating(atan(p.y, p.x) / kRound * floor(dial2 + 0.5) + dial3 * depth * 3.0));
    return mix(first, mix(second, third, clamp(1.0 - r * 1.8 + bent * 0.5, 0.0, 1.0)), drawn * smoothstep(0.02, 0.3, r));
})"},
    {"horizon", "Horizon", PatternGroup::Lines, {{{"Cells", 3, 30, 10, DialKind::Count}, {"Horizon", 0.2f, 0.8f, 0.55f}, {"Sun", 0, 0.35f, 0.16f}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    float y = uv.y - dial2;
    vec2 p = plane(uv), s = (uv - vec2(0.5, dial2 - dial3 * 0.45)) * vec2(aspect, 1.0);
    vec3 c = mix(first, second, 0.45 * exp(-abs(y) * 7.0));
    if (dial3 > 0.0) {
        float low = clamp(s.y / dial3, -1.0, 1.0), cut = bands(uv.y * 52.0) * smoothstep(-0.2, 0.0, low);
        c = mix(c, mix(third, second, low * 0.5 + 0.5), filled((length(s) - dial3) / grown) * (1.0 - cut));
        c += third * 0.25 * exp(-max(length(s) - dial3, 0.0) * 9.0) * step(dial3, length(s));
    }
    if (y <= 0.0) return c;
    float z = 0.16 / (y + 0.004);
    vec2 q = vec2(p.x * z * 2.2, z + time * 0.28) * dial1;
    vec3 ground = mix(first, second, 0.4 * exp(-y * 9.0));
    return mix(ground, mix(second, third, bent * 0.7), max(grating(q.x * 0.5), grating(q.y)) * smoothstep(0.0, 0.1, y));
})"},
    {"strands", "Strands", PatternGroup::Lines, {{{"Strands", 1, 24, 11, DialKind::Count}, {"Height", 0, 0.5f, 0.2f}, {"Spread", 0, 1, 0.4f}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 c = first;
    for (int i = 0; i < 24; i++) {
        if (float(i) >= dial1) break;
        float t = float(i) / max(dial1 - 1.0, 1.0), a = p.x * (4.0 + t) + time * 0.8 + t * 4.0 * dial3, b = p.x * 2.1 - time * 0.45 + t * 2.4 * dial3;
        float y = dial2 * sin(a) * cos(b), slope = dial2 * ((4.0 + t) * cos(a) * cos(b) - 2.1 * sin(a) * sin(b));
        c = mix(c, mix(second, third, t), stroke((p.y - y - (t - 0.5) * dial3 * 0.25) / sqrt(1.0 + slope * slope) / grown));
    }
    return c;
})"},
    {"plexus", "Plexus", PatternGroup::Lines, {{{"Cells", 3, 16, 6, DialKind::Count}, {"Reach", 0.6f, 1.8f, 1.4f}, {"Points", 0, 1, 0.5f}}}, true, true, R"(
vec2 star(vec2 name) { return 0.5 + 0.38 * vec2(sin(time * (0.3 + 0.5 * noise(name)) + noise(name + 3.3) * kRound), cos(time * (0.3 + 0.5 * noise(name + 7.7)) + noise(name + 5.1) * kRound)); }
float link(vec2 q, vec2 a, vec2 b) {
    vec2 way = b - a;
    float far = length(q - a - way * clamp(dot(q - a, way) / dot(way, way), 0.0, 1.0));
    return stroke(far / dial1 / grown) * smoothstep(dial2, dial2 * 0.55, length(way));
}
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1, cell = floor(q), at[9];
    q -= cell;
    for (int i = 0; i < 9; i++) {
        vec2 there = vec2(i % 3 - 1, i / 3 - 1);
        at[i] = there + star(cell + there);
    }
    float drawn = max(max(link(q, at[1], at[3]), link(q, at[1], at[5])), max(link(q, at[7], at[3]), link(q, at[7], at[5]))), dots = 0.0;
    for (int i = 0; i < 9; i++) {
        if (i != 4) drawn = max(drawn, link(q, at[4], at[i]));
        dots = max(dots, filled((length(q - at[i]) - 0.09 * dial3) / dial1 / grown));
    }
    // The glow of those that only pass by, too: it would end at the edge of the cell.
    if (glow > 0.0) {
        for (int i = 0; i < 2; i++) {
            drawn = max(drawn, max(max(link(q, at[i], at[i + 1]), link(q, at[i + 6], at[i + 7])), max(link(q, at[i * 3], at[i * 3 + 3]), link(q, at[i * 3 + 2], at[i * 3 + 5]))));
        }
    }
    return mix(mix(first, ink(p), drawn * 0.8), third, dial3 > 0.0 ? dots : 0.0);
})"},
    {"paths", "Paths", PatternGroup::Lines, {{{"Cells", 2, 20, 6, DialKind::Count}, {"Tracks", 1, 6, 3, DialKind::Count}, {"Spread", 0, 1, 0.9f}}}, true, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1, name = floor(q), f = fract(q) - 0.5;
    if (noise(name + 2.0) > 0.5) f.x = -f.x;
    float r = length(f - 0.5) < length(f + 0.5) ? length(f - 0.5) : length(f + 0.5), tracks = floor(dial2 + 0.5), nearest = 1.0;
    for (int i = 0; i < 6; i++) {
        if (float(i) >= tracks) break;
        nearest = min(nearest, abs(r - 0.5 - (tracks < 1.5 ? 0.0 : (float(i) / (tracks - 1.0) - 0.5) * dial3 * 0.4)));  // farther out they would meet those of the other corner
    }
    float light = smoothstep(0.55, 0.8, soft(p * 3.0 + vec2(time * 0.35, time * 0.2)));
    return mix(first, mix(ink(p), third, light), stroke(nearest / dial1 / grown) * (0.55 + 0.45 * light));
})"},
    {"grid", "Retro grid", PatternGroup::Lines, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    float y = uv.y - 0.45;
    if (y < 0.0) return mix(first, second, smoothstep(0.2, 0.0, -y) * 0.6);
    vec2 floor_ = vec2((uv.x - 0.5) * aspect / (y + 0.04), 0.35 / (y + 0.04) + time * 1.4);
    vec2 line = abs(fract(floor_ * 1.6) - 0.5);
    float near = smoothstep(0.0, 0.3, y);
    return mix(first, second, smoothstep(0.42, 0.5, max(line.x, line.y)) * near + (1.0 - near) * 0.6 * smoothstep(0.1, 0.0, y));
})"},
    // ---------------------------------------------------------------- shapes
    {"dots", "Dots", PatternGroup::Shapes, {{{"Cells", 4, 50, 18, DialKind::Count}, {"Size", 0.05f, 1, 0.6f}, {"Wave", 0, 1, 0.8f}}}, false, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1;
    vec3 c = first;
    // The four around, not only the nearest: their glow reaches farther than their cell.
    for (int i = 0; i < 4; i++) {
        vec2 name = floor(q - 0.5) + vec2(i % 2, i / 2) + 0.5, at = name / dial1;
        float wave = 0.5 + 0.5 * sin(length(at) * 8.0 - time * 1.5 + soft(at * 2.5 + time * 0.1) * 5.0);
        float r = 0.48 * dial2 * mix(1.0, wave, dial3);
        c += (mix(second, third, max(wave * wave, bent)) - first) * filled((length(q - name) - r) / dial1 / grown) * smoothstep(0.0, 0.04, r);
    }
    return c;
})"},
    {"cells", "Cells", PatternGroup::Shapes, {{{"Cells", 2, 16, 6, DialKind::Count}, {"Filled", 0, 1, 0.5f}, {"Edges", 0, 1, 1}}}, true, true, R"(
vec2 heart(vec2 id) { return id + 0.5 + 0.4 * sin(time * 0.5 * (0.4 + vec2(noise(id), noise(id + 9.0))) + kRound * vec2(noise(id + 4.0), noise(id + 6.0))); }
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1, cell = floor(q), name = cell, middle = vec2(0.0);
    float near = 9.0, edge = 9.0;
    for (int i = 0; i < 9; i++) {
        vec2 id = cell + vec2(i % 3 - 1, i / 3 - 1), way = heart(id) - q;
        if (dot(way, way) < near) { near = dot(way, way); middle = way; name = id; }
    }
    // The nearest edge is not always the one towards the second nearest heart: all around are asked.
    for (int i = 0; i < 25; i++) {
        vec2 there = vec2(i % 5 - 2, i / 5 - 2);
        if (i == 12 || dot(there, there) > 7.0) continue;
        vec2 way = heart(name + there) - q;
        edge = min(edge, dot(0.5 * (middle + way), normalize(way - middle)));
    }
    edge /= dial1 * grown;
    vec3 inner = mix(first, ramp(0.25 + 0.75 * blink(name, 0.35)), dial2 * (1.0 - 0.6 * smoothstep(0.0, 0.7, sqrt(near))));
    return mix(inner, ink(p), stroke(edge) * dial3);
})"},
    {"mosaic", "Mosaic", PatternGroup::Shapes, {{{"Cells", 2, 40, 10, DialKind::Count}, {"Gap", 0, 0.6f, 0.08f}, {"Round", 0, 1, 0.2f}}}, false, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1;
    float wide = 0.5 - dial2 * 0.5, r = wide * dial3, drawn = 0.0;
    // The four around, not only the nearest: their glow reaches farther than their cell.
    for (int i = 0; i < 4; i++) {
        vec2 name = floor(q - 0.5) + vec2(i % 2, i / 2), k = abs(q - name - 0.5) - wide + r;
        float light = blink(name, 0.5);
        drawn += (0.06 + 0.94 * light * light * light) * filled((length(max(k, 0.0)) + min(max(k.x, k.y), 0.0) - r) / dial1 / grown);
    }
    return mix(first, ink(p), min(drawn, 1.0));
})"},
    {"hills", "Hills", PatternGroup::Shapes, {{{"Layers", 2, 9, 6, DialKind::Count}, {"Height", 0, 0.4f, 0.13f}, {"Shade", 0, 1, 0.5f}}}, false, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 c = first;
    for (int i = 0; i < 9; i++) {
        float n = float(i);
        if (n >= dial1) break;
        float t = (n + 1.0) / dial1, a = p.x * (3.0 + noise(vec2(n, 1.0)) * 2.0) + time * (0.25 + 0.3 * noise(vec2(n, 2.0))) + n * 2.4;
        float crest = -0.42 + 0.9 * (n + 0.4) / dial1 + dial2 * (0.65 * sin(a) + 0.35 * sin(a * 1.9 - time * 0.3));
        float rise = dial2 * (3.0 + noise(vec2(n, 1.0)) * 2.0) * (0.65 * cos(a) + 0.665 * cos(a * 1.9 - time * 0.3)), far = (crest - p.y) / sqrt(1.0 + rise * rise) / grown;
        c *= 1.0 - dial3 * 0.6 * exp(-max(far, 0.0) * 22.0);
        c = mix(c, ramp(t), filled(far));
    }
    return c;
})"},
    {"zigzag", "Zigzag", PatternGroup::Shapes, {{{"Bands", 2, 30, 9, DialKind::Count}, {"Height", 0, 1, 0.45f}, {"Speed", -3, 3, 0.5f, DialKind::Number}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float x = (p.y + abs(fract(p.x * 3.0) - 0.5) * dial2 * 0.7) * dial1 + time * dial3;
    return mix(first, mix(second, third, mod(floor((x - 0.5) * 0.5), 2.0)), bands(x));
})"},
    {"truchet", "Woven", PatternGroup::Shapes, {{{"Cells", 2, 20, 6, DialKind::Count}, {"Width", 0.1f, 0.9f, 0.5f}, {"Speed", 0, 3, 0.6f, DialKind::Number}}}, false, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p * dial1, name = floor(q), f = fract(q) - 0.5;
    if (noise(name + 5.0) > 0.5) f.x = -f.x;
    // Where two bands meet, one goes over the other, with a gap beside it.
    float over = abs(length(f - 0.5) - 0.5), under = abs(length(f + 0.5) - 0.5), wide = dial2 * 0.5, part = 1.0 / dial1 / grown;
    float top = filled((over - wide) * part), low = filled((under - wide) * part) * clamp(0.5 + (over - wide - 0.05) * part * size.y, 0.0, 1.0);
    vec3 tint = mix(second, third, smoothstep(0.3, 0.7, soft(p * 2.6 + vec2(time * 0.3, -time * 0.2) * dial3)));
    return mix(mix(first, tint * (0.72 + 0.28 * smoothstep(wide, 0.0, under)), low), tint * (0.72 + 0.28 * smoothstep(wide, 0.0, over)), top);
})"},
    {"kaleidoscope", "Kaleido", PatternGroup::Shapes, {{{"Sides", 3, 16, 6, DialKind::Count}, {"Detail", 0.5f, 4, 1.5f, DialKind::Number}, {"Speed", 0, 3, 0.7f, DialKind::Number}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float part = kRound / floor(dial1 + 0.5), a = abs(mod(atan(p.y, p.x) + time * 0.05 * dial3, part) - part * 0.5), now = time * dial3;
    vec2 q = length(p) * vec2(cos(a), sin(a)) * dial2 * 1.6;
    for (int i = 0; i < 4; i++) q = spun(abs(q) - vec2(0.32, 0.2) - 0.06 * sin(now * 0.4 + float(i)), 0.7 + 0.15 * sin(now * 0.23)) * 1.25;
    float v = 0.5 + 0.5 * sin(q.x * 4.0 + sin(q.y * 3.0 + now * 0.6));
    return ramp(v) * (0.75 + 0.25 * cos(q.y * 5.0));
})"},
    {"stripes", "Stripes", PatternGroup::Shapes, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    float wave = sin((uv.x * aspect + uv.y) * 32.0 - time * 2.0);
    return mix(first, second, smoothstep(-0.08, 0.08, wave));
})"},
    {"bubbles", "Bubbles", PatternGroup::Shapes, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec3 color = mix(first, second, uv.y * 0.35);
    for (int i = 0; i < 14; i++) {
        float n = float(i), r = 0.03 + 0.09 * noise(vec2(n, 1.0));
        vec2 place = vec2(noise(vec2(n, 2.0)) * aspect, 1.2 - 1.4 * fract(noise(vec2(n, 3.0)) + time * (0.03 + 0.05 * noise(vec2(n, 4.0)))));
        color = mix(color, second, 0.4 * smoothstep(r, r - 0.006, distance(uv * vec2(aspect, 1.0), place)));
    }
    return color;
})"},
    // ---------------------------------------------------------------- colors
    {"plain", "Plain", PatternGroup::Colors, {}, false, false, "vec3 pattern(vec2 uv) { return first; }"},
    {"gradient", "Gradient", PatternGroup::Colors, {}, false, false, "vec3 pattern(vec2 uv) { return mix(first, second, uv.y); }"},
    {"blend", "Blend", PatternGroup::Colors, {{{"Focus", 1, 14, 5, DialKind::Number}, {"Spots", 3, 8, 5, DialKind::Count}, {"Motion", 0, 3, 1, DialKind::Number}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 all = vec3(0.0);
    float weight = 0.0;
    for (int i = 0; i < 8; i++) {
        float n = float(i);
        if (n >= dial2) break;
        vec2 at = 0.5 * vec2(sin(time * dial3 * (0.17 + 0.05 * n) + n * 2.4) * max(aspect, 0.7), cos(time * dial3 * (0.13 + 0.06 * n) + n * 1.7));
        float w = exp(-dot(p - at, p - at) * dial1) + 0.0001;
        all += (i % 3 == 0 ? first : i % 3 == 1 ? second : third) * w;
        weight += w;
    }
    return all / weight;
})"},
    {"aurora", "Aurora", PatternGroup::Colors, {{{"Curtains", 1, 5, 3, DialKind::Count}, {"Height", 0.1f, 1, 0.45f}, {"Rays", 0, 1, 0.6f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 c = first * (1.0 - 0.35 * uv.y);
    for (int i = 0; i < 5; i++) {
        float n = float(i);
        if (n >= dial1) break;
        float foot = -0.12 + 0.17 * n + 0.13 * sin(p.x * 3.1 + time * 0.3 + n * 2.0) + 0.16 * (soft(vec2(p.x * 2.3 - time * 0.12, n * 7.7 + 0.77)) - 0.5), up = foot - p.y;
        float light = up > 0.0 ? exp(-up / (dial2 * 0.42)) : exp(up * 45.0);
        light *= mix(1.0, soft(vec2(p.x * 26.0 + n * 9.0 + sin(up * 5.0 + time * 0.4), time * 0.6)) * 1.5, dial3);
        c = mix(c, mix(third, second, clamp(up / dial2 * 1.6, 0.0, 1.0)), clamp(light * 0.75, 0.0, 1.0));
    }
    return c;
})"},
    {"marble", "Marble", PatternGroup::Colors, {{{"Size", 0.5f, 6, 1.8f, DialKind::Number}, {"Folds", 0, 5, 2.6f, DialKind::Number}, {"Shine", 0, 1, 0.35f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv) * dial1;
    float a = folds(p + vec2(time * 0.06, 0.0)), b = folds(p + dial2 * vec2(a, soft(p + 5.2)) + vec2(1.7, 9.2 - time * 0.07));
    float v = smoothstep(0.2, 0.8, b), vein = 1.0 - abs(2.0 * fract(b * 3.0) - 1.0);
    return ramp(v) + dial3 * 0.7 * third * pow(vein, 9.0);
})"},
    {"lava", "Lava", PatternGroup::Colors, {{{"Drops", 2, 12, 8, DialKind::Count}, {"Size", 0.04f, 0.25f, 0.11f}, {"Soft", 0, 1, 0.15f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    float field = 0.0;
    for (int i = 0; i < 12; i++) {
        float n = float(i);
        if (n >= dial1) break;
        vec2 at = vec2((noise(vec2(n, 1.0)) - 0.5) * aspect + 0.08 * sin(time * 0.4 + n), 0.62 * sin(time * (0.12 + 0.16 * noise(vec2(n, 2.0))) + n * 2.4));
        float r = dial2 * (0.6 + 0.8 * noise(vec2(n, 3.0)));
        field += r * r / (dot(p - at, p - at) + 0.0001);
    }
    float edge = 0.02 + dial3 * 0.9;
    return mix(mix(first, second, 0.15 * uv.y), mix(second, third, clamp((field - 1.0) * 0.45, 0.0, 1.0)), smoothstep(1.0 - edge, 1.0 + edge, field));
})"},
    {"water", "Water", PatternGroup::Colors, {{{"Size", 1, 12, 6, DialKind::Number}, {"Sharp", 1, 10, 3, DialKind::Number}, {"Light", 0, 1, 0.8f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv) * dial1;
    p += 0.5 * vec2(soft(p * 0.8 + time * 0.2), soft(p * 0.8 + 19.0 - time * 0.17));
    float a = 1.0 - abs(2.0 * soft(p + vec2(time * 0.21, time * 0.13)) - 1.0), b = 1.0 - abs(2.0 * soft(spun(p, 1.1) * 1.2 - vec2(time * 0.17, -time * 0.1) + 40.0) - 1.0);
    float light = pow(a * b, dial2 * 0.6), deep = soft(p * 0.4 + time * 0.05);
    return mix(mix(first, second, deep), third, clamp(light * dial3 * 1.1, 0.0, 1.0));
})"},
    {"glow", "Glow", PatternGroup::Colors, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);
    return mix(second, first, smoothstep(0.0, 0.75, length(p - 0.12 * vec2(sin(time * 0.5), cos(time * 0.4)))));
})"},
    {"silk", "Silk", PatternGroup::Colors, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = uv * vec2(aspect, 1.0) * 2.4;
    for (int i = 1; i < 5; i++) p += vec2(sin(p.y * 1.7 + time * 0.35 + float(i)), cos(p.x * 1.4 - time * 0.28 + float(i))) * 0.45;
    return mix(first, second, 0.5 + 0.5 * sin(p.x + p.y));
})"},
    // ---------------------------------------------------------------- light
    {"stars", "Stars", PatternGroup::Light, {{{"Many", 0.1f, 1, 0.6f}, {"Speed", 0, 4, 1, DialKind::Number}, {"Size", 0.1f, 1, 0.4f}}}, false, true, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 c = mix(first, second, 0.12 * folds(p * 2.0 + time * 0.02));
    for (int i = 0; i < 6; i++) {
        float n = float(i), z = fract(n / 6.0 + time * 0.06 * dial2), many = mix(16.0, 1.0, z);
        vec2 q = spun(p, n * 1.3) * many + n * 17.3, name = floor(q), at = 0.2 + 0.6 * vec2(noise(name), noise(name + 4.0));
        float far = (length(q - name - at) - 0.07 * dial3 * (0.4 + noise(name + 1.0))) / many;
        float there = step(noise(name + 8.0), dial1) * smoothstep(0.0, 0.25, z) * smoothstep(1.0, 0.85, z);
        c = mix(c, mix(third, second, noise(name + 2.0) * 0.6), filled(far / grown) * there);
    }
    return c;
})"},
    {"bokeh", "Bokeh", PatternGroup::Light, {{{"Lights", 4, 24, 16, DialKind::Count}, {"Size", 0.02f, 0.25f, 0.1f}, {"Soft", 0, 1, 0.35f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv);
    vec3 c = mix(first, second, 0.1 * uv.y);
    for (int i = 0; i < 24; i++) {
        float n = float(i);
        if (n >= dial1) break;
        float r = dial2 * (0.5 + noise(vec2(n, 1.0))), now = time * (0.02 + 0.03 * noise(vec2(n, 5.0)));
        vec2 at = vec2((noise(vec2(n, 2.0)) - 0.5) * aspect * 1.2 + 0.05 * sin(time * 0.3 + n), (0.5 + r) * (1.0 - 2.0 * fract(noise(vec2(n, 3.0)) + now)));
        float far = length(p - at), light = smoothstep(r, r * (0.94 - dial3 * 0.94), far) * (0.65 + 0.35 * smoothstep(r * 0.6, r, far));
        c = mix(c, mix(second, third, noise(vec2(n, 4.0))), light * (0.25 + 0.4 * blink(vec2(n, 6.0), 0.4)));
    }
    return c;
})"},
    {"beams", "Beams", PatternGroup::Light, {{{"Beams", 2, 30, 10, DialKind::Number}, {"Reach", 0.2f, 2, 1.1f}, {"Dust", 0, 1, 0.3f}}}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = plane(uv), q = p - vec2(0.18 * sin(time * 0.11), -0.72);
    float a = atan(q.x, q.y), r = length(q);
    float light = soft(vec2(a * dial1 * 1.5 + time * 0.16, 3.85)) * soft(vec2(a * dial1 * 2.7 - time * 0.11, 10.0)) * 2.2;
    light = light * light * exp(-r / dial2) * 1.6;
    float dust = smoothstep(0.93, 1.0, soft(p * 34.0 + vec2(time * 0.4, -time * 0.5))) * dial3 * light * 2.0;
    return mix(mix(first, mix(second, third, clamp(light * 0.8, 0.0, 1.0)), clamp(light, 0.0, 1.0)), third, clamp(dust, 0.0, 1.0));
})"},
    {"rays", "Rays", PatternGroup::Light, {}, false, false, R"(
vec3 pattern(vec2 uv) {
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);
    float wave = sin(atan(p.y, p.x) * 12.0 + time * 0.8);
    return mix(first, second, smoothstep(-0.06, 0.06, wave) * smoothstep(0.02, 0.1, length(p)));
})"},
};

}  // namespace

std::span<const std::string_view> patternGroups() { return kGroups; }
std::span<const PatternEntry> patterns() { return kPatterns; }
const PatternEntry* findPattern(std::string_view id) { return findEntry(patterns(), id); }

}  // namespace kortavo::render
