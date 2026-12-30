// Transitions that fade, or go through light.
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

using enum TransitionGroup;

constexpr TransitionEntry kEntries[] = {
    {"dissolve", "Dissolve", Fade, "vec4 transition(vec2 uv) { return mix(from(uv), to(uv), progress); }"},
    {"black", "Black", Fade, "vec4 transition(vec2 uv) { return vec4((progress < 0.5 ? from(uv) : to(uv)).rgb * abs(progress * 2.0 - 1.0), 1.0); }"},
    {"blur", "Blur", Fade, R"(
vec4 transition(vec2 uv) {
    float reach = 0.06 * sin(3.14159 * progress);
    vec4 a = vec4(0.0), b = vec4(0.0);
    for (int i = 0; i < 20; i++) {
        float r = sqrt((float(i) + 0.5) / 20.0) * reach, angle = float(i) * 2.39996;
        vec2 p = uv + vec2(cos(angle) / aspect, sin(angle)) * r;
        a += from(p);
        b += to(p);
    }
    return mix(a, b, smoothstep(0.3, 0.7, progress)) / 20.0;
})"},
    {"film-dissolve", "Film fade", Fade, R"(
// Mixed as light is, not as numbers: what is bright stays longer, as on film.
vec4 transition(vec2 uv) {
    vec4 a = from(uv), b = to(uv);
    return sqrt(mix(a * a, b * b, eased(progress)));
})"},
    {"luma", "Luma fade", Fade, R"(
vec4 transition(vec2 uv) {
    float dark = 1.0 - lumaOf(from(uv).rgb);
    return both(uv, smoothstep(0.0, 0.35, progress * 1.35 - dark));
})"},
    {"shadows", "Shadows", Fade, R"(
vec4 transition(vec2 uv) {
    return both(uv, smoothstep(0.0, 0.35, progress * 1.35 - lumaOf(from(uv).rgb)));
})"},
    {"additive", "Additive", Fade, R"(
vec4 transition(vec2 uv) {
    return min(from(uv) * min(2.0 - 2.0 * progress, 1.0) + to(uv) * min(2.0 * progress, 1.0), 1.0);
})"},
    {"gray", "Gray", Fade, R"(
vec4 transition(vec2 uv) {
    vec4 c = both(uv, smoothstep(0.3, 0.7, progress));
    return vec4(mix(c.rgb, vec3(lumaOf(c.rgb)), smoothstep(0.0, 0.8, swell())), c.a);
})"},
    {"grain", "Grain", Fade, R"(
vec4 transition(vec2 uv) {
    float grain = noise(floor(uv * vec2(aspect, 1.0) * 420.0));
    return both(uv, smoothstep(0.0, 0.25, progress * 1.25 - grain));
})"},
    {"exposure", "Exposure", Fade, R"(
vec4 transition(vec2 uv) {
    vec4 a = from(0.5 + (uv - 0.5) * (1.0 - 0.08 * progress)), b = to(0.5 + (uv - 0.5) * (0.92 + 0.08 * progress));
    vec4 screened = 1.0 - (1.0 - a) * (1.0 - b);
    return mix(mix(a, screened, smoothstep(0.0, 0.4, progress)), b, smoothstep(0.5, 1.0, progress));
})"},
    {"echo", "Echo", Fade, R"(
vec4 transition(vec2 uv) {
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 6; i++) {
        float late = float(i) / 5.0;
        vec2 p = 0.5 + (uv - 0.5) * (1.0 - 0.22 * late * swell());
        sum += both(p, eased(clamp(progress * 1.5 - late * 0.5, 0.0, 1.0)));
    }
    return sum / 6.0;
})"},
    {"white", "Flash", Light, R"(
vec4 transition(vec2 uv) {
    float flash = 1.0 - abs(progress * 2.0 - 1.0);
    return mix(progress < 0.5 ? from(uv) : to(uv), vec4(1.0), flash * flash);
})"},
    {"light-leak", "Light leak", Light, R"(
vec4 transition(vec2 uv) {
    vec2 p = spot(uv);
    vec4 c = both(uv, smoothstep(0.0, 0.5, progress * 1.5 - uv.x));
    float far = abs(uv.x + (uv.y - 0.5) * 0.35 - mix(-0.3, 1.3, progress));
    float leak = (1.0 - smoothstep(0.0, 0.75, far)) * swell() * (0.45 + 1.1 * cloud(p * 1.4 + vec2(progress * 2.0, progress)));
    vec3 light = mix(vec3(1.0, 0.22, 0.04), vec3(1.0, 0.82, 0.45), smoothstep(0.2, 1.0, leak)) * leak * 1.4;
    return vec4(1.0 - (1.0 - c.rgb) * (1.0 - min(light, 1.0)), 1.0);
})"},
    {"flare", "Lens flare", Light, R"(
vec4 transition(vec2 uv) {
    vec4 c = both(uv, smoothstep(0.4, 0.6, progress));
    vec2 source = vec2(mix(-0.45, 0.45, progress) * aspect, -0.1), d = spot(uv) - source;
    float s = swell(), core = 0.012 / (dot(d, d) + 0.012), streak = exp(-abs(d.y) * 45.0) * exp(-abs(d.x) * 1.1);
    vec3 light = vec3(1.0, 0.95, 0.88) * core + vec3(0.3, 0.55, 1.0) * streak;
    // Its reflections in the glass lie on the other side of the middle.
    for (int i = 1; i < 4; i++) {
        float r = length(spot(uv) + source * float(i) * 0.45), size_ = 0.03 + 0.035 * float(i);
        light += vec3(0.25, 0.4 - 0.08 * float(i), 0.12 * float(i)) * (1.0 - smoothstep(size_ - 0.012, size_, r)) * 0.5;
    }
    light += pow(s, 12.0) * 0.9;
    return vec4(1.0 - (1.0 - c.rgb) * (1.0 - min(light * s, 1.0)), 1.0);
})"},
    {"overexpose", "Overlight", Light, R"(
vec4 transition(vec2 uv) {
    float s = swell();
    vec4 c = both(uv, smoothstep(0.42, 0.58, progress));
    return vec4(min(c.rgb * (1.0 + 9.0 * pow(s, 4.0)) + pow(s, 10.0) * 0.75, 1.0), 1.0);
})"},
    {"rays", "Light rays", Light, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.35, 0.65, progress), s = swell();
    vec2 source = vec2(mix(0.2, 0.8, progress), 0.1);
    vec3 rays = vec3(0.0);
    for (int i = 0; i < 20; i++) {
        float n = (float(i) + noise(gl_FragCoord.xy)) / 20.0;
        rays += max(both(mix(uv, source, n * 0.75), t).rgb - 0.35, 0.0) * (1.0 - n);
    }
    return vec4(min(both(uv, t).rgb + rays * vec3(1.0, 0.9, 0.7) * 0.2 * s + 0.35 * pow(s, 6.0), 1.0), 1.0);
})"},
    {"bokeh", "Bokeh", Light, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.35, 0.65, progress), s = swell();
    vec4 c = vec4(0.0);
    for (int i = 0; i < 14; i++) {
        float r = sqrt((float(i) + 0.5) / 14.0) * 0.05 * s, angle = float(i) * 2.39996;
        c += both(uv + vec2(cos(angle) / aspect, sin(angle)) * r, t) / 14.0;
    }
    vec3 light = vec3(0.0);
    for (int i = 0; i < 3; i++) {
        float layer = float(i);
        vec2 p = (spot(uv) + vec2(progress * (0.12 + 0.1 * layer), -progress * 0.1)) * (2.6 + layer * 1.3) + layer * 17.0;
        vec2 cell = floor(p), away = fract(p) - 0.5 - (vec2(noise(cell), noise(cell + 31.0)) - 0.5) * 0.4;
        float r = 0.14 + 0.15 * noise(cell + 57.0), d = length(away);
        float disc = (1.0 - smoothstep(r - 0.02, r, d)) * (0.55 + 0.45 * smoothstep(r * 0.6, r, d));
        light += mix(vec3(1.0, 0.55, 0.2), vec3(1.0, 0.85, 0.7), noise(cell + 83.0)) * disc * step(0.35, noise(cell + 11.0)) * 0.6;
    }
    return vec4(1.0 - (1.0 - c.rgb) * (1.0 - min(light * smoothstep(0.1, 0.9, s), 1.0)), 1.0);
})"},
    {"prism", "Prism", Light, R"(
vec4 transition(vec2 uv) {
    float t = smoothstep(0.35, 0.65, progress), s = smoothstep(0.0, 1.0, swell());
    vec2 p = spot(uv);
    // Each face of the glass bends the light another way, and each color a little more.
    float face = floor((atan(p.y, p.x) + 3.14159 + progress * 1.5) / 1.0472) * 1.0472;
    vec2 bend = vec2(cos(face) / aspect, sin(face)) * 0.16 * s;
    vec3 c = vec3(both(folded(uv + bend * 0.8), t).r, both(folded(uv + bend), t).g, both(folded(uv + bend * 1.2), t).b);
    return vec4(min(c * (1.0 + 0.25 * s), 1.0), 1.0);
})"},
    {"light-sweep", "Sweep", Light, R"(
vec4 transition(vec2 uv) {
    float d = uv.x * 0.8 + uv.y * 0.2 - mix(-0.2, 1.2, progress);
    vec3 light = vec3(1.0, 0.93, 0.8) * (exp(-abs(d) * 14.0) * 0.8 + exp(-abs(d) * 90.0)) * min(swell() * 4.0, 1.0);
    return vec4(min(both(uv, 1.0 - smoothstep(-0.01, 0.01, d)).rgb + light, 1.0), 1.0);
})"},
};

}  // namespace

std::span<const TransitionEntry> lightTransitions() { return kEntries; }

}  // namespace kortavo::render
