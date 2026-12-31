#include "gl/shaders.h"

namespace kortavo::gl {
namespace {

constexpr std::string_view kSettings = R"(
uniform vec3 first, second, third;
uniform float dial1, dial2, dial3, zoom, turn, line, glow, bend, bendSize;
const float kRound = 6.2831853;
float bent = 0.0;    // how far this place was pushed, 0 to 1
float grown = 1.0;   // how much of the pattern lies on one canvas height here

vec2 plane(vec2 uv) { return (uv - 0.5) * vec2(aspect, 1.0); }
vec2 spun(vec2 p, float angle) { return mat2(cos(angle), sin(angle), -sin(angle), cos(angle)) * p; }

// ---- chance without corners
vec2 slope(vec2 name) {
    vec3 q = fract(name.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy) * 2.0 - 1.0;
}
// Around 0. The corners of its cells have slopes, not heights: heights would be flat around each corner, and what
// follows them would run straight and then turn at once.
float swell(vec2 p) {
    vec2 i = floor(p), f = fract(p), k = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    const vec2 s = vec2(1.0, 0.0);
    return mix(mix(dot(slope(i), f), dot(slope(i + s), f - s), k.x), mix(dot(slope(i + s.yx), f - s.yx), dot(slope(i + 1.0), f - 1.0), k.x), k.y);
}
// Between 0 and 1, which it nears without ever being cut off: that would be a corner in all that follows it.
float soft(vec2 p) {
    float s = 2.8 * swell(p * 0.65);
    return 0.5 + 0.5 * s / sqrt(1.0 + s * s);
}
// Not cut off anywhere, but hardly ever beyond 0 and 1.
float folds(vec2 p) {
    float all = 0.0, part = 0.5;
    p *= 0.65;
    for (int i = 0; i < 4; i++) {
        all += part * swell(p);
        p = spun(p, 0.6) * 2.03 + 17.1;
        part *= 0.5;
    }
    return 0.5 + 1.36 * all;
}
// Something with this name that lights up and goes out, 0 to 1.
float blink(vec2 name, float rate) {
    float now = time * rate + noise(name) * 20.0, turnOf = floor(now);
    return mix(noise(name + turnOf * 1.7), noise(name + (turnOf + 1.0) * 1.7), smoothstep(0.0, 1.0, fract(now)));
}

// ---- lines and edges, from distances in canvas heights
float halo(float far) { return glow * 0.6 * exp(-max(far, 0.0) / (0.004 + 0.022 * glow)); }
float stroke(float far) {
    float pixel = 1.0 / size.y, wide = max(line * 0.5, 0.55 * pixel);
    far = abs(far);
    return min(1.0 - smoothstep(wide - 0.6 * pixel, wide + 0.6 * pixel, far) + halo(far - wide), 1.0);
}
// Below 0: inside.
float filled(float far) { return min(clamp(0.5 - far * size.y, 0.0, 1.0) + halo(far), 1.0); }

float steepness(float x) { return length(vec2(dFdx(x), dFdy(x))) * size.y; }
// How far it is to where x is a whole number, wherever x comes from: angles that begin again too.
float gapOf(float x, out float steep) {
    steep = max(min(steepness(fract(x)), steepness(fract(x + 0.5))), 0.0001);
    return abs(fract(x - 0.5) - 0.5) / steep;
}
// A line at each whole number of x. They fade before they are too many to tell apart.
float grating(float x) {
    float steep, far = gapOf(x, steep);
    return stroke(far) * smoothstep(1.5, 5.0, size.y / steep);
}
// 0 and 1 in turns, from one whole number to the next.
float bands(float x) {
    float steep, far = gapOf(x, steep);
    return 0.5 + (mod(floor(x), 2.0) - 0.5) * clamp(far * size.y * 1.4, 0.0, 1.0);
}

// ---- colors
vec3 ramp(float t) { return t < 0.5 ? mix(first, second, max(t, 0.0) * 2.0) : mix(second, third, min(t, 1.0) * 2.0 - 1.0); }
// Of what is drawn: the third color where the pattern is bent, and here and there.
vec3 ink(vec2 p) { return mix(second, third, clamp(bent * 0.8 + 0.6 * smoothstep(0.45, 0.8, soft(p * 1.4 + vec2(time * 0.07, -time * 0.05))), 0.0, 1.0)); }
)";

constexpr std::string_view kNoWarp = "vec2 warp(vec2 p) { return vec2(0.0); }\n";

// A trace of chance at the end: without it, dark gradients have steps that can be seen.
constexpr std::string_view kMain = R"(
void main() {
    vec2 p = spun(plane(uv), radians(turn)) / zoom;
    vec2 push = warp(p / bendSize) * bend * bendSize;
    bent = 1.0 - exp(-length(push) * 7.0);
    p += push;
    grown = max(sqrt(abs(determinant(mat2(dFdx(p), dFdy(p))))) * size.y, 0.0001);
    vec3 c = clamp(pattern(p / vec2(aspect, 1.0) + 0.5), 0.0, 1.0);
    color = vec4(clamp(c + (noise(gl_FragCoord.xy) - 0.5) / 255.0, 0.0, 1.0), 1.0);
}
)";

}  // namespace

BentPattern::BentPattern(const render::PatternEntry& pattern, const render::WarpEntry* warp)
    : id(std::string(pattern.id) + '+' + std::string(warp == nullptr ? "" : warp->id)), pattern(pattern), warp(warp) {}

std::string patternShader(const BentPattern& bent) {
    return joined({kHeader, kTools, kSettings, bent.pattern.code, "\n", bent.warp == nullptr ? kNoWarp : bent.warp->code, kMain});
}

}  // namespace kortavo::gl
