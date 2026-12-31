#include "gl/shaders.h"

#include "gl/objects.h"

namespace kortavo::gl {

const std::string_view kHeader = R"(#version 300 es
precision highp float;
in vec2 uv;
out vec4 color;
)";

const std::string_view kTools = R"(
uniform float time, aspect;
uniform vec2 size;
float noise(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float lumaOf(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
)";

std::string joined(std::initializer_list<std::string_view> parts) {
    std::string all;
    for (const std::string_view part : parts) all += part;
    return all;
}

namespace {

constexpr std::string_view kCloud = R"(
float cloud(vec2 p) {
    float sum = 0.0, weight = 0.53;
    for (int i = 0; i < 4; i++) {
        vec2 cell = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        sum += weight * mix(mix(noise(cell), noise(cell + vec2(1.0, 0.0)), f.x), mix(noise(cell + vec2(0.0, 1.0)), noise(cell + 1.0), f.x), f.y);
        p = p * 2.03 + 7.0;
        weight *= 0.5;
    }
    return sum;
}
)";

// What is far away turns into the color of the fog.
constexpr std::string_view kFog = R"(
uniform float fog, eye;  // how thick, and from which distance on
uniform vec3 fogColor;
vec3 fogged(vec3 c) { return fog > 0.0 ? mix(c, fogColor, 1.0 - exp(-fog * 2.0 * max(1.0 / gl_FragCoord.w - eye, 0.0))) : c; }
)";

}  // namespace

const std::string_view kQuadVertex = R"(#version 300 es
uniform vec2 center, extent;  // in canvas heights; the extent is half the size
uniform float angle, aspect;
uniform vec2 more;  // how much is drawn beyond the edges, as a part of the size
uniform vec2 tilt;  // into the depth, around the lying and the standing axis
uniform vec2 slant;  // rows pushed aside, columns pushed down: timeline/slant.h
uniform float lean;  // the upper edge to the right, by so much of the height
uniform float inSpace;  // 1: `place` says where it is, and not the center, the angle and the tilt
uniform mat4 place;
out vec2 uv;
void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vec2 p = (corner * 2.0 - 1.0) * extent * (1.0 + more);
    uv = 0.5 + (corner - 0.5) * (1.0 + more);
    p.y += p.x * slant.y;
    p.x += p.y * slant.x;
    if (inSpace > 0.5) {
        gl_Position = place * vec4(p, 0.0, 1.0);
        return;
    }
    p.x -= p.y * lean;
    float depth = p.y * sin(tilt.x) + p.x * sin(tilt.y);
    p *= cos(tilt.yx);
    // Seen from one and a half canvas heights away.
    float w = max(1.0 + depth / 1.5, 0.1);
    p = center * w + vec2(p.x * cos(angle) - p.y * sin(angle), p.x * sin(angle) + p.y * cos(angle));
    gl_Position = vec4(p.x * 2.0 / aspect, p.y * 2.0, 0.0, w);
})";

const std::string_view kCanvasVertex = R"(#version 300 es
uniform float upsideDown;
out vec2 uv;
void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    uv = corner;
    gl_Position = vec4(corner.x * 2.0 - 1.0, (corner.y * 2.0 - 1.0) * (upsideDown > 0.5 ? -1.0 : 1.0), 0.0, 1.0);
})";

std::string importShader(bool external) {
    constexpr std::string_view kBody = R"(
uniform int quarterTurns;  // clockwise
uniform vec2 used;
void main() {
    vec2 p = uv;
    for (int i = 0; i < quarterTurns; i++) p = vec2(p.y, 1.0 - p.x);
    color = texture(picture, p * used);
})";
    if (!external) return joined({kHeader, "uniform sampler2D picture;", kBody});
    std::string source = joined({kHeader, "uniform samplerExternalOES picture;", kBody});
    // Extensions come right after the version.
    source.insert(source.find('\n') + 1, "#extension GL_OES_EGL_image_external_essl3 : require\n");
    return source;
}

std::string copyShader() { return joined({kHeader, R"(
uniform sampler2D picture;
uniform float opacity, ground;
void main() {
    color = texture(picture, uv) * opacity;
    color.rgb += ground * (1.0 - color.a);
})"}); }

std::string matteShader() { return joined({kHeader, R"(
uniform sampler2D onBlack, onWhite;
void main() {
    vec3 dark = texture(onBlack, uv).rgb, apart = texture(onWhite, uv).rgb - dark;
    float alpha = clamp(1.0 - (apart.r + apart.g + apart.b) / 3.0, 0.0, 1.0);
    color = vec4(min(dark, alpha), alpha);
})"}); }

std::string blurShader() {
    return joined({kHeader, R"(
uniform sampler2D picture;
uniform vec2 reach;  // one step
void main() {
    vec4 sum = texture(picture, uv) * 0.1964;
    sum += (texture(picture, uv + reach * 1.411) + texture(picture, uv - reach * 1.411)) * 0.2969;
    sum += (texture(picture, uv + reach * 3.294) + texture(picture, uv - reach * 3.294)) * 0.0945;
    sum += (texture(picture, uv + reach * 5.176) + texture(picture, uv - reach * 5.176)) * 0.0104;
    color = sum;
})"});
}

std::string solidShader() {
    return joined({kHeader, kTools, R"(
uniform sampler2D face;       // the flat layer with its whole look, and nothing around it
uniform vec2 faceSize;        // in pixels
uniform vec3 eyeAt, across, down, ahead;  // render::Sight
uniform vec2 extent;          // half of the size of the face
uniform float halfDepth, taper, shade;
uniform int side, back;       // timeline::SolidSide and SolidBack
uniform vec3 sideColor, backColor;
uniform vec3 toX, toY;        // how the axes of the layer lie for the eye
uniform vec3 light;
uniform float opacity, ground, fog, eye;
uniform vec3 fogColor;

// Everything is turned around when the back has to be read, or it would not fit its own outline.
float turned;

float depthOf(float z) { return halfDepth > 0.0 ? clamp((z + halfDepth) / (2.0 * halfDepth), 0.0, 1.0) : 0.0; }
vec2 placeOf(vec3 p) {
    vec2 q = p.xy / (extent * max(1.0 + taper * depthOf(p.z), 0.001));
    return vec2(q.x * turned, q.y) * 0.5 + 0.5;
}
// Soft at the edges of the picture, as it is at those within it.
float within(vec2 q) {
    vec2 inside = clamp((0.5 - abs(q - 0.5)) * faceSize + 0.5, 0.0, 1.0);
    return inside.x * inside.y;
}
vec4 faceAt(vec2 q) { return texture(face, q) * within(q); }
float solidAt(vec2 q) { return textureLod(face, q, 0.0).a * within(q); }
// The color of what is solid here, or a little further `inwards`: at the very edge there is next to none.
vec3 inkAt(vec2 q, vec2 inwards) {
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 4; i++) sum += textureLod(face, clamp(q + inwards * float(i), 1.0 / faceSize, 1.0 - 1.0 / faceSize), 0.0);
    return sum.rgb / max(sum.a, 0.01);
}
bool isGap(float z) { return side == 3 && fract(depthOf(z) * 7.999) > 0.45; }

vec3 sideAt(vec3 p) {
    vec2 q = placeOf(p), e = 2.0 / faceSize;
    float far = depthOf(p.z);
    // Away from what is solid.
    vec2 out2 = vec2(solidAt(q - vec2(e.x, 0.0)) - solidAt(q + vec2(e.x, 0.0)), solidAt(q - vec2(0.0, e.y)) - solidAt(q + vec2(0.0, e.y)));
    vec3 normal = toX * out2.x * turned + toY * out2.y;
    float lit = dot(normal, normal) > 1e-6 ? 0.5 + 0.5 * dot(normalize(normal), light) : 0.5;
    vec3 own = inkAt(q, dot(out2, out2) > 1e-6 ? -normalize(out2) / faceSize : vec2(0.0));
    if (side == 4) {
        float line = pow(abs(fract(far * 3.0) * 2.0 - 1.0), 6.0);
        return own * 0.12 + sideColor * (0.18 + line);
    }
    vec3 c = side == 1 ? sideColor : side == 2 ? mix(own, sideColor, far) : own;
    // Of the same color as the front, it would not be told from it.
    if (side == 0) lit *= 0.85;
    return c * mix(1.0, 0.08 + 0.92 * lit * lit, shade);
}

void main() {
    vec2 at = gl_FragCoord.xy / size * 2.0 - 1.0;
    vec3 way = ahead + at.x * across + at.y * down;
    bool isBehind = eyeAt.z > 0.0;
    turned = isBehind && back != 0 ? -1.0 : 1.0;
    color = vec4(ground);
    if (isBehind && back == 3) return;

    // Where the look goes into the box around it, and where it leaves. It has gone as far as the depth for the eye is.
    float flatWay = abs(way.z) < 1e-6 ? 1e-6 : way.z;
    vec2 ends = (vec2(-halfDepth, halfDepth) - eyeAt.z) / flatWay;
    float first = max(min(ends.x, ends.y), 0.02), last = max(ends.x, ends.y);
    if (halfDepth > 0.0) {
        vec2 most = extent * max(1.0, 1.0 + taper), safe = vec2(abs(way.x) < 1e-6 ? 1e-6 : way.x, abs(way.y) < 1e-6 ? 1e-6 : way.y);
        vec2 a = (-most - eyeAt.xy) / safe, b = (most - eyeAt.xy) / safe;
        first = max(first, max(min(a.x, b.x), min(a.y, b.y)));
        last = min(last, min(max(a.x, b.x), max(a.y, b.y)));
    }
    if (last < first) return;

    vec4 result = vec4(0.0);
    float gone = first;
    vec3 enters = eyeAt + way * first;
    bool onCap = abs(eyeAt.z) > halfDepth && abs(abs(enters.z) - halfDepth) < 1e-4 + halfDepth * 1e-3;
    if (onCap) {
        result = faceAt(placeOf(enters));
        if (isBehind && back == 2) result.rgb = backColor * result.a;
    }
    if (halfDepth > 0.0 && result.a < 0.99) {
        vec3 leaves = eyeAt + way * last;
        float pixels = length((placeOf(leaves) - placeOf(enters)) * faceSize);
        int steps = clamp(int(pixels / 1.5) + 1, side == 3 ? 32 : 2, 72);
        float before = first, most = 0.0, nearest = first, hit = -1.0;
        for (int i = 0; i <= steps; i++) {
            // Not on the ends themselves: there it is the front or the back.
            float now = mix(first, last, (float(i) + 0.02) / (float(steps) + 0.04));
            vec3 p = eyeAt + way * now;
            float solid = isGap(p.z) ? 0.0 : solidAt(placeOf(p));
            if (solid > most) {
                most = solid;
                nearest = now;
            }
            if (solid > 0.5) {
                hit = now;
                break;
            }
            before = now;
        }
        vec3 paint = vec3(0.0);
        float covered = 0.0;
        if (hit > 0.0) {
            for (int i = 0; i < 6; i++) {
                float middle = (before + hit) * 0.5;
                vec3 p = eyeAt + way * middle;
                if (!isGap(p.z) && solidAt(placeOf(p)) > 0.5) hit = middle;
                else before = middle;
            }
            covered = 1.0;
        } else if (most > 0.0) {
            // Past its edge by less than a pixel.
            covered = most * 2.0;
            hit = nearest;
        }
        if (covered > 0.0) {
            vec3 p = eyeAt + way * hit;
            vec2 q = placeOf(p);
            // The front of a sheet shows the picture, darker the farther it is.
            paint = side == 3 && solidAt(q) > 0.9 ? mix(inkAt(q, vec2(0.0)), sideColor, 0.25 + 0.5 * depthOf(p.z)) * (1.0 - 0.5 * shade * depthOf(p.z)) : sideAt(p);
            if (!onCap) gone = hit;
        }
        covered = min(covered, 1.0);
        result += vec4(clamp(paint, 0.0, 1.0), 1.0) * covered * (1.0 - result.a);
    }
    if (fog > 0.0) result.rgb = mix(result.rgb, fogColor * result.a, 1.0 - exp(-fog * 2.0 * max(gone - eye, 0.0)));
    result *= opacity;
    color = vec4(result.rgb + ground * (1.0 - result.a), result.a);
})"});
}

std::string layerShader() {
    return joined({kHeader, kTools, kFog, R"(
uniform sampler2D picture;
uniform vec4 crop;       // left, top, width, height
uniform vec2 flip;       // 1 where it is mirrored
uniform float opacity, blur, shown;  // blur: how far it reaches, in canvas heights
uniform float melts;     // 1: a blur goes over the edges of the picture and is empty beyond them
uniform float ground;     // 1: white where there is nothing, for the darker of two
uniform vec2 shape;      // width and height of what is seen, in canvas heights

uniform float exposure, contrast, saturation, temperature, tint, highlights, shadows, fade, vignette, sharpness, grain;
uniform vec3 lift, gamma, gain;
uniform float gradeContrast, gradeSaturation, gradeAmount;
uniform vec3 halo, redFrom, greenFrom, blueFrom, shadowTint, highlightTint;
uniform float curve, vibrance, density, skinSpared, gradeGrain;

uniform int curved, shifted;  // 1: the curves, and the shifts of the hues, do something
uniform sampler2D tones;      // the curves in the first row, the shifts in the second
uniform highp sampler3D lut;
uniform float lutAmount, lutSize;
uniform vec3 lutFrom, lutTo;  // the colors at its corners

uniform int maskShape;   // 0: none
uniform vec4 maskPlace;  // x, y, size, angle
uniform float maskFeather, maskInverted;
uniform highp sampler2D maskField;  // of a free one: what maskShader() found

uniform int keyCount;    // 0: no green screen
uniform vec3 keys[4];
uniform vec4 keyMatch;   // 1 for the exact way, reach, soft range, how much the light counts
uniform vec4 keyMatte;   // black, white; shrink and feather in heights of the picture
uniform vec2 keySpill;   // how much is taken off, how far other hues are kept
uniform float showsMatte;

uniform float isCutOut, cutInverted;
uniform sampler2D cut;   // what stays of the picture, much smaller than it
uniform vec2 cutSize, cutEdge;  // cutEdge: shrink and feather in heights of the picture

uniform vec4 hold;       // x, y, angle and zoom: moves the picture under its edges, to stand still
uniform float whole;     // width by height of all of the picture

vec2 toPicture(vec2 p) {
    vec2 at = crop.xy + mix(p, 1.0 - p, flip) * crop.zw;
    if (hold.w <= 1.0) return at;
    vec2 middle = (at - 0.5) * vec2(whole, 1.0) / hold.w;
    float c = cos(hold.z), s = sin(hold.z);
    return (vec2(middle.x * c - middle.y * s, middle.x * s + middle.y * c) + hold.xy) / vec2(whole, 1.0) + 0.5;
}
vec4 at(vec2 p) { return texture(picture, toPicture(clamp(p, 0.0, 1.0))); }

vec4 sampled() {
    if (blur > 0.0) {
        // Each pixel turns the samples another way: without it, their pattern would be seen.
        vec4 sum = vec4(0.0);
        float weight = 0.0, turn = noise(gl_FragCoord.xy) * 6.28319;
        for (int i = 0; i < 40; i++) {
            float r = sqrt((float(i) + 0.5) / 40.0), a = float(i) * 2.39996 + turn, w = exp(-2.5 * r * r);
            vec2 p = uv + vec2(cos(a), sin(a)) * r * blur / shape;
            vec2 inside = step(vec2(0.0), p) * step(p, vec2(1.0));
            sum += at(p) * w * mix(1.0, inside.x * inside.y, melts);
            weight += w;
        }
        return sum / weight;
    }
    vec4 c = at(uv);
    if (sharpness > 0.0) {
        vec2 e = 1.2 / size;
        vec4 around = (at(uv + vec2(e.x, 0.0)) + at(uv - vec2(e.x, 0.0)) + at(uv + vec2(0.0, e.y)) + at(uv - vec2(0.0, e.y))) / 4.0;
        c.rgb = clamp(c.rgb + (c.rgb - around.rgb) * sharpness * 2.5, 0.0, c.a);
    }
    return c;
}

vec3 adjusted(vec3 c) {
    c *= exp2(exposure * 1.6);
    c *= vec3(1.0 + temperature * 0.22, 1.0 - tint * 0.14, 1.0 - temperature * 0.22);
    float light = lumaOf(c);
    c += c * highlights * 0.7 * smoothstep(0.35, 1.0, light);
    c += shadows * 0.32 * (1.0 - smoothstep(0.0, 0.55, light)) * (0.25 + c);
    c = (c - 0.5) * (contrast < 0.0 ? 1.0 + contrast * 0.7 : 1.0 + contrast * 1.1) + 0.5;
    c = mix(vec3(lumaOf(c)), c, saturation < 0.0 ? 1.0 + saturation : 1.0 + saturation * 1.4);
    return mix(c, c * 0.72 + 0.16, fade);
}

float strongest(vec3 c) { return max(c.r, max(c.g, c.b)); }

vec3 looked(vec3 c) {
    vec3 place = clamp((c - lutFrom) / (lutTo - lutFrom), 0.0, 1.0);
    return mix(c, texture(lut, (place * (lutSize - 1.0) + 0.5) / lutSize).rgb, lutAmount);
}

vec3 toneOf(float at, float row) { return texture(tones, vec2((at * 255.0 + 0.5) / 256.0, row)).rgb; }

vec3 throughCurves(vec3 c) { return vec3(toneOf(c.r, 0.25).r, toneOf(c.g, 0.25).g, toneOf(c.b, 0.25).b); }

vec3 withHuesShifted(vec3 c) {
    float high = strongest(c), low = -strongest(-c), range = high - low;
    if (range < 0.004) return c;
    float hue = (high == c.r ? mod((c.g - c.b) / range, 6.0) : high == c.g ? (c.b - c.r) / range + 2.0 : (c.r - c.g) / range + 4.0) / 6.0;
    vec3 shift = toneOf(hue, 0.75);
    // What is nearly grey has a hue only by chance.
    float counts = smoothstep(0.02, 0.12, range);
    hue += shift.x * counts / 12.0;  // up to 30 degrees
    vec3 pure = clamp(abs(fract(hue + vec3(0.0, 2.0, 1.0) / 3.0) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
    c = low + range * pure;
    c = mix(vec3(lumaOf(c)), c, max(1.0 + shift.y * counts, 0.0));
    return clamp(c * exp2(shift.z * 1.3 * counts * range / high), 0.0, 1.0);
}

// The light of bright places, spread out.
vec3 spread() {
    vec3 sum = vec3(0.0);
    float turn = noise(gl_FragCoord.xy) * 6.28319;
    for (int i = 0; i < 24; i++) {
        float r = (float(i) + 0.5) / 24.0, a = float(i) * 2.39996 + turn;
        vec4 near = at(uv + vec2(cos(a), sin(a)) * r * 0.045 / shape);
        sum += near.rgb * smoothstep(0.55, 0.95, (lumaOf(near.rgb) + strongest(near.rgb)) / 2.0) * (1.0 - r);
    }
    return sum / 6.0;  // twice their mean: lamps are small
}

float chromaOf(vec3 c) { return strongest(c) + strongest(-c); }

// 1 for the colors skin has, light or dark: from red to orange, neither grey nor glaring.
float skinned(vec3 c) {
    float strength = chromaOf(c) / max(strongest(c), 0.001);
    float hue = (c.g - c.b) / max(c.r - c.b, 0.001);
    return step(c.b, c.g) * smoothstep(0.0, 0.05, c.r - c.g) * smoothstep(0.1, 0.25, strength) * (1.0 - smoothstep(0.75, 0.95, strength)) * (1.0 - smoothstep(0.6, 0.85, hue));
}

vec3 graded(vec3 c) {
    vec3 g = c;
    if (strongest(halo) > 0.0) g = 1.0 - (1.0 - g) * (1.0 - min(spread() * halo, 1.0));
    g = vec3(dot(g, redFrom), dot(g, greenFrom), dot(g, blueFrom));
    g = pow(max(g * gain + lift, 0.0), 1.0 / gamma);
    g = (g - 0.5) * gradeContrast + 0.5;
    if (curve > 0.0) {
        vec3 inside = clamp(g, 0.0, 1.0);
        g = mix(g, inside * inside * (3.0 - 2.0 * inside), curve);
    }
    g = mix(vec3(lumaOf(g)), g, gradeSaturation);
    if (vibrance != 0.0 || density > 0.0) {
        g = clamp(g, 0.0, 1.0);
        float strong = chromaOf(g);
        g = mix(vec3(lumaOf(g)), g, 1.0 + vibrance * (1.0 - strong)) * (1.0 - density * strong * 0.5);
    }
    float light = clamp(lumaOf(g), 0.0, 1.0), dark = 1.0 - light;
    vec3 tint = shadowTint * (6.75 * light * dark * dark * (1.0 - skinSpared * skinned(c))) + highlightTint * (6.75 * light * light * dark);
    g += tint - lumaOf(tint);
    return mix(c, g, gradeAmount);
}

float grained() { return noise(floor(uv * size) + fract(time) * 97.0) - 0.5; }

float box(vec2 p, vec2 b) { vec2 d = abs(p) - b; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0); }
float heart(vec2 p) {
    p = vec2(abs(p.x), 0.55 - p.y) / 1.05;
    if (p.x + p.y > 1.0) return length(p - vec2(0.25, 0.75)) - 0.35355;
    vec2 a = p - vec2(0.0, 1.0), b = p - 0.5 * max(p.x + p.y, 0.0);
    return sqrt(min(dot(a, a), dot(b, b))) * sign(p.x - p.y);
}
float star(vec2 p) {
    float a = mod(atan(p.x, -p.y) + 0.628318, 1.256637) - 0.628318;
    vec2 q = length(p) * vec2(cos(a), abs(sin(a)));
    vec2 tip = vec2(0.95, 0.0), dent = 0.42 * vec2(0.809017, 0.587785), edge = dent - tip;
    vec2 d = q - tip;
    return (d.x * edge.y - d.y * edge.x) / length(edge);
}

// Between four texels, by hand: each has its number in two parts.
float freely(vec2 p) {
    ivec2 last = textureSize(maskField, 0) - 1;
    vec2 at = clamp(p, 0.0, 1.0) * vec2(last + 1) - 0.5, part = fract(at);
    ivec2 low = ivec2(floor(at));
    vec4 d;
    for (int i = 0; i < 4; i++) d[i] = dot(texelFetch(maskField, clamp(low + ivec2(i & 1, i >> 1), ivec2(0), last), 0).rg, vec2(256.0, 1.0)) * 255.0 / 65535.0;
    return mix(mix(d[0], d[1], part.x), mix(d[2], d[3], part.x), part.y) * 2.0 - 1.0;
}

float masked() {
    if (maskShape == 0) return 1.0;
    vec2 p = (uv * 2.0 - 1.0 - maskPlace.xy) * vec2(shape.x / shape.y, 1.0);
    float s = sin(maskPlace.w), k = cos(maskPlace.w), much = max(maskPlace.z, 0.01);
    p = vec2(p.x * k + p.y * s, -p.x * s + p.y * k);
    float d;
    if (maskShape == 1) d = p.y;
    else if (maskShape == 2) d = abs(p.y) - much * 0.6;
    else if (maskShape == 3) d = length(p) - much;
    else if (maskShape == 4) d = box(p, vec2(much * 1.2, much * 0.8)) ;
    else if (maskShape == 5) d = heart(p / much) * much;
    else if (maskShape == 6) d = star(p / much) * much;
    else d = freely(uv);
    float soft = maskFeather * 0.5 + fwidth(p.y);
    float inside = 1.0 - smoothstep(-soft, soft, d);
    return mix(inside, 1.0 - inside, maskInverted);
}

// A color without its brightness: shadows on the green stay green.
const mat3x2 kChroma = mat3x2(-0.169, 0.5, -0.331, -0.419, 0.5, -0.081);

float apartFrom(vec3 wall, vec3 rgb) {
    vec2 wanted = kChroma * wall, has = kChroma * rgb;
    float strength = length(wanted);
    // Grey walls have nothing but their brightness.
    if (keyMatch.x > 0.5 || strength < 0.05) return length(vec3(has - wanted, (lumaOf(rgb) - lumaOf(wall)) * max(keyMatch.w, 1.0 - smoothstep(0.03, 0.08, strength))));
    vec2 way = wanted / strength;
    return 1.0 - (dot(has, way) - abs(dot(has, vec2(-way.y, way.x)))) / strength;  // 0: the wall, 1: a grey
}

float stays(vec4 c) {
    if (c.a <= 0.0) return 0.0;
    float apart = 100.0;
    for (int i = 0; i < keyCount; i++) apart = min(apart, apartFrom(keys[i], c.rgb / c.a));
    float part = smoothstep(keyMatch.y, keyMatch.y + max(keyMatch.z, 0.005), apart);
    return clamp((part - keyMatte.x) / max(keyMatte.y - keyMatte.x, 0.01), 0.0, 1.0);
}

float matte(vec4 c) {
    float reach = abs(keyMatte.z) + keyMatte.w;
    if (reach <= 0.0) return stays(c);
    // The part of a disc that stays tells how far the edge is.
    float sum = 0.0;
    for (int i = 0; i < 24; i++) {
        float r = sqrt((float(i) + 0.5) / 24.0), a = float(i) * 2.39996;
        sum += stays(at(uv + vec2(cos(a) * shape.y / shape.x, sin(a)) * r * reach));
    }
    float inside = (sum / 12.0 - 1.0) * reach, soft = max(keyMatte.w, 0.75 / size.y);
    return smoothstep(-soft, soft, inside - keyMatte.z);
}

// Takes the light of the wall off, and leaves the brightness.
vec3 withoutSpill(vec3 rgb) {
    float near = 1.0;
    for (int i = 0; i < keyCount; i++) {
        vec2 wanted = kChroma * keys[i], has = kChroma * rgb;
        float strength = length(wanted);
        if (strength < 0.03) continue;
        vec2 way = wanted / strength;
        if (keyMatch.x > 0.5) near = 1.0 - smoothstep(keyMatch.y, keyMatch.y + keyMatch.z + 0.25, distance(has, wanted));
        vec2 off = way * max(dot(has, way) - abs(dot(has, vec2(-way.y, way.x))) * keySpill.y, 0.0) * keySpill.x * near;
        rgb -= vec3(1.402 * off.y, -0.344 * off.x - 0.714 * off.y, 1.772 * off.x);
    }
    return rgb;
}

float cutAt(vec2 p) {
    float part = texture(cut, toPicture(clamp(p, 0.0, 1.0))).r;
    return mix(part, 1.0 - part, cutInverted);
}

// What stays of a pixel, by the matte. That is coarse, so at an edge those around that look like the pixel decide with it. An
// edge also has the light of what was behind it: there the color comes from where the matte is sure.
float cutOut(inout vec3 rgb) {
    float part = cutAt(uv);
    vec2 texel = 1.0 / (cutSize * crop.zw);
    float reach = abs(cutEdge.x) + cutEdge.y;
    if (reach > 0.0) {
        float sum = 0.0;
        for (int i = 0; i < 24; i++) {
            float r = sqrt((float(i) + 0.5) / 24.0), a = float(i) * 2.39996;
            sum += cutAt(uv + vec2(cos(a) * shape.y / shape.x, sin(a)) * r * reach);
        }
        float inside = (sum / 12.0 - 1.0) * reach, soft = max(cutEdge.y, texel.y);
        part = smoothstep(-soft, soft, inside - cutEdge.x);
    }
    if (part <= 0.004 || part >= 0.996) return part;
    float like = 0.0, likeSum = 0.0, sureSum = 0.0;
    vec3 sure = vec3(0.0);
    for (int i = 0; i < 20; i++) {
        float r = sqrt((float(i) + 0.5) / 20.0), a = float(i) * 2.39996;
        vec2 way = vec2(cos(a), sin(a)) * r * texel;
        vec4 near = at(uv + way * 1.5);
        vec3 off = near.rgb / max(near.a, 0.001) - rgb;
        float weight = exp(-40.0 * dot(off, off));
        like += weight * cutAt(uv + way * 1.5);
        likeSum += weight;
        float known = pow(cutAt(uv + way * 5.0), 4.0) + 0.0001;
        near = at(uv + way * 5.0);
        sure += known * near.rgb / max(near.a, 0.001);
        sureSum += known;
    }
    if (reach <= 0.0) part = like / max(likeSum, 0.001);
    rgb = mix(sure / sureSum, rgb, part);
    return part;
}

void main() {
    vec4 c = sampled();
    vec3 rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    float alpha = c.a;
    if (keyCount > 0) {
        alpha *= matte(c);
        rgb = withoutSpill(rgb);
    }
    if (isCutOut > 0.5) alpha *= cutOut(rgb);
    if (lutAmount > 0.0) rgb = looked(clamp(rgb, 0.0, 1.0));
    rgb = clamp(adjusted(rgb), 0.0, 1.0);
    if (curved > 0) rgb = throughCurves(rgb);
    if (shifted > 0) rgb = withHuesShifted(rgb);
    if (gradeAmount > 0.0) rgb = graded(rgb);  // most pictures have no filter
    if (vignette > 0.0) rgb *= 1.0 - vignette * smoothstep(0.35, 0.95, length((uv - 0.5) * vec2(1.25)));
    if (grain > 0.0) rgb += grained() * grain * 0.35;
    if (gradeGrain * gradeAmount > 0.0) {
        float light = clamp(lumaOf(rgb), 0.0, 1.0);
        rgb += grained() * gradeGrain * gradeAmount * 0.35 * (0.3 + 2.8 * light * (1.0 - light));
    }
    rgb = fogged(rgb);
    if (showsMatte > 0.5) {
        rgb = vec3(alpha);
        alpha = 1.0;
    }
    // Smooth edges for pictures that are turned.
    vec2 edge = min(uv, 1.0 - uv) / max(fwidth(uv), vec2(1e-6));
    if (blur == 0.0 || melts == 0.0) alpha *= clamp(min(edge.x, edge.y) + 0.5, 0.0, 1.0);
    alpha *= masked() * (shown > 1.0 ? 1.0 : 1.0 - step(shown, uv.x)) * opacity;
    color = vec4(clamp(rgb, 0.0, 1.0) * alpha + ground * (1.0 - alpha), alpha);
})"});
}

const std::string_view kBodyVertex = R"(#version 300 es
layout(location = 0) in vec3 at;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 part;
layout(location = 3) in vec4 tint;
uniform mat4 body, screen;  // to the eye, and from there to the screen
uniform vec3 stretch;
out vec3 seen, outward;
out vec2 uv;
out vec4 own;
void main() {
    vec4 place = body * vec4(at * stretch, 1.0);
    seen = place.xyz;
    outward = mat3(body) * (normal / stretch);
    uv = part;
    own = tint;
    gl_Position = screen * place;
})";

std::string bodyShader() {
    return joined({kHeader, kFog, R"(
in vec3 seen, outward;
in vec4 own;
uniform sampler2D picture;
uniform float hasPicture, shine, ambience;
uniform vec4 ink;
uniform vec3 light;  // where it comes from
void main() {
    vec4 c = ink * own;
    if (hasPicture > 0.5) {
        vec4 p = texture(picture, uv);
        c *= vec4(p.a > 0.0 ? p.rgb / p.a : vec3(0.0), p.a);
    }
    vec3 n = normalize(outward), back = normalize(-seen);
    if (dot(n, back) < 0.0) n = -n;  // the inside of something open
    float lit = ambience + (1.0 - ambience) * max(dot(n, light), 0.0);
    float glint = pow(max(dot(n, normalize(light + back)), 0.0), mix(6.0, 120.0, shine)) * shine * 0.8;
    vec3 rgb = min(c.rgb * lit + glint * (1.0 - ambience), 1.0);
    color = vec4(fogged(rgb) * c.a, c.a);
})"});
}

// Numbers of light are added up here, and only at the end turned into what a screen shows. The surroundings, which shiny
// things need to look like anything, are those of a studio: a floor, a bright ceiling and two lamps.
std::string surfaceShader() {
    return joined({kHeader, kFog, R"(
in vec3 seen, outward;
in vec4 own;
uniform sampler2D picture, normals, roughs, metals, shades, glows;
uniform float hasPicture, isCover, hasNormals, hasRoughs, hasMetals, hasShades, hasGlows;
uniform vec3 roughFrom, metalFrom;  // which color of the picture has the number
uniform float roughness, metal, relief, occlusion, cutoff, polish, solid, unlit, ambience;
uniform vec4 ink;
uniform vec3 light, glow;
uniform mat4 scene;  // from there to the eye
const float kPi = 3.14159265;
const vec3 kLamp = vec3(-0.477, -0.668, -0.573), kBehind = vec3(0.83, -0.25, 0.5);

vec3 lightOf(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }
// Very bright light gets softly to white, instead of losing its form at once.
vec3 shownOf(vec3 c) {
    vec3 over = max(c - 0.8, 0.0);
    return pow(min(c, 0.8) + 0.2 * (1.0 - exp(-over / 0.2)), vec3(1.0 / 2.2));
}
// What comes from the studio in a direction, blurred as a rough surface blurs it.
vec3 studio(vec3 r, float rough) {
    float up = -r.y, sharp = mix(90.0, 2.5, sqrt(rough));
    float room = mix(0.2, 1.0, smoothstep(-0.25 - rough * 0.6, 0.3 + rough * 0.6, up));
    float lamps = 2.6 * exp(sharp * (dot(r, kLamp) - 1.0)) + 1.6 * exp(sharp * (dot(r, normalize(kBehind)) - 1.0));
    return vec3(room + lamps * mix(1.0, 0.4, rough));
}
// Turned by the bumps of the picture. The screen itself tells which way the picture lies on the surface.
vec3 bumped(vec3 n) {
    vec3 bump = texture(normals, uv).xyz * 2.0 - 1.0;
    vec3 dx = dFdx(seen), dy = dFdy(seen);
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    vec3 a = cross(dy, n), b = cross(n, dx);
    vec3 across = a * ux.x + b * uy.x, down = a * ux.y + b * uy.y;
    float longest = max(dot(across, across), dot(down, down));
    if (longest < 1e-20) return n;
    float scale = sign(dot(dx, a)) * inversesqrt(longest) * relief;
    return normalize(across * scale * bump.x - down * scale * bump.y + n * max(bump.z, 0.05));
}
void main() {
    vec4 c = ink * own;
    if (hasPicture > 0.5) {
        vec4 p = texture(picture, uv);
        c *= isCover > 0.5 ? vec4(p.a > 0.0 ? p.rgb / p.a : vec3(0.0), p.a) : p;
    }
    if (c.a < cutoff) discard;
    float alpha = solid > 0.5 ? 1.0 : c.a;
    vec3 base = lightOf(c.rgb);
    if (unlit > 0.5) {
        color = vec4(fogged(c.rgb) * alpha, alpha);
        return;
    }
    vec3 back = normalize(-seen), n = normalize(outward), flat_ = cross(dFdx(seen), dFdy(seen));
    if (dot(flat_, back) < 0.0) flat_ = -flat_;
    if (dot(n, flat_) < 0.0) n = -n;  // the inside of something open
    if (hasNormals > 0.5) n = bumped(n);

    float rough = roughness, metallic = metal, shade = 1.0;
    if (hasRoughs > 0.5) rough *= dot(texture(roughs, uv).rgb, roughFrom);
    if (hasMetals > 0.5) metallic *= dot(texture(metals, uv).rgb, metalFrom);
    if (hasShades > 0.5) shade = mix(1.0, texture(shades, uv).r, occlusion);
    rough = 1.0 - (polish <= 1.0 ? (1.0 - rough) * polish : mix(1.0 - rough, 1.0, min((polish - 1.0) / 1.5, 1.0)));
    rough = clamp(rough, 0.06, 1.0);

    vec3 matte = base * (1.0 - metallic), mirrored = mix(vec3(0.04), base, metallic);
    float nv = clamp(dot(n, back), 0.02, 1.0), nl = max(dot(n, light), 0.0);

    // The lamp of the camera (GGX).
    vec3 half_ = normalize(light + back);
    float nh = max(dot(n, half_), 0.0), a2 = rough * rough * rough * rough, d = nh * nh * (a2 - 1.0) + 1.0, k = rough * rough * 0.5;
    float spread = a2 / (kPi * d * d), hidden = 0.25 / ((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k));
    vec3 edge = mirrored + (1.0 - mirrored) * pow(1.0 - max(dot(half_, back), 0.0), 5.0);
    float direct = (1.0 - ambience) * nl;
    vec3 diffuse = matte * direct, glint = edge * min(spread * hidden, 40.0) * direct * 1.6;

    // The studio around, which is as bright as the light that is everywhere.
    vec3 there = n * mat3(scene), r = reflect(-back, n) * mat3(scene);
    float bright = ambience * sqrt(ambience), high = -there.y;
    float around = 0.7 + 0.3 * high + 0.45 * max(dot(there, kLamp), 0.0);
    vec4 q = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float bend = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y;
    vec2 much = vec2(-1.04, 1.04) * bend + q.zw;
    diffuse += matte * around * bright * shade;
    // Metal shows nothing but what is around it: it keeps some of that when it is dark.
    glint += (mirrored * much.x + much.y) * studio(r, rough) * mix(bright, 1.0, 0.25 * metallic * (1.0 - bright)) * shade;

    vec3 shining = glow;
    if (hasGlows > 0.5) shining *= lightOf(texture(glows, uv).rgb);
    float covered = solid > 0.5 ? 1.0 : alpha + (1.0 - alpha) * clamp(max(glint.r, max(glint.g, glint.b)), 0.0, 1.0);
    vec3 all = (diffuse * alpha + glint) / max(covered, 0.001) + shining;
    color = vec4(fogged(shownOf(all)) * covered, covered);
})"});
}

std::string effectShader(const render::EffectEntry& effect) {
    return joined({kHeader, kTools, R"(
uniform sampler2D picture;
uniform float amount, dial1, dial2, dial3, left, since, count;
uniform vec3 ink;
uniform vec2 middle, extent;
vec4 at(vec2 p) { return texture(picture, p); }
vec4 seen(vec2 p) {
    vec2 inside = step(vec2(0.0), p) * step(p, vec2(1.0));
    return at(p) * inside.x * inside.y;
}
vec2 towards(float degrees_) { return vec2(cos(radians(degrees_)) / aspect, sin(radians(degrees_))); }
vec2 turnedAround(vec2 p, float angle, vec2 around) {
    vec2 q = (p - around) * vec2(aspect, 1.0);
    return around + vec2(q.x * cos(angle) - q.y * sin(angle), q.x * sin(angle) + q.y * cos(angle)) / vec2(aspect, 1.0);
}
vec2 turned(vec2 p, float angle) { return turnedAround(p, angle, middle); }
)", kCloud, R"(
// Color without more of it than its alpha allows.
vec4 kept(vec3 rgb, float a) { return vec4(clamp(rgb, 0.0, a), a); }
vec4 apart(vec2 p, vec2 shift) {
    vec4 here = at(p), before = at(p - shift), after = at(p + shift);
    return vec4(before.r, here.g, after.b, max(here.a, max(before.a, after.a)));
}
// The light of what is brighter than `least`, within `reach` canvas heights.
vec3 lightAround(vec2 p, float reach, float least) {
    vec3 sum = vec3(0.0);
    float turn = noise(p * size) * 1.2;
    for (int i = 0; i < 36; i++) {
        float r = sqrt((float(i) + 0.5) / 36.0) * reach, angle = float(i) * 2.39996 + turn;
        vec3 near = at(p + vec2(cos(angle) / aspect, sin(angle)) * r).rgb;
        sum += near * smoothstep(least, min(least + 0.4, 1.0), lumaOf(near));
    }
    return sum / 36.0;
}
vec3 lighter(vec3 rgb, vec3 light) { return rgb + light - rgb * light; }
// How much of the picture lies around a place outside of it.
float bodyAround(vec2 p, float reach) {
    float sum = 0.0, turn = noise(p * size) * 6.28319;
    for (int i = 0; i < 28; i++) {
        float r = sqrt((float(i) + 0.5) / 28.0) * reach, angle = float(i) * 2.39996 + turn;
        sum += at(p + vec2(cos(angle) / aspect, sin(angle)) * r).a;
    }
    return sum / 28.0;
}
// The ray through `p`, from one and a half canvas heights away, meets the leaning picture.
vec4 inSpace(vec2 p, float back, float aside) {
    vec3 ray = vec3((p - middle) * vec2(aspect, 1.0), 1.5);
    vec3 across = vec3(cos(aside), 0.0, sin(aside)), down = vec3(-sin(back) * sin(aside), cos(back), sin(back) * cos(aside));
    vec3 normal = cross(across, down);
    float facing = dot(ray, normal);
    if (abs(facing) < 0.001) return vec4(0.0);
    vec3 hit = ray * (1.5 * normal.z / facing) - vec3(0.0, 0.0, 1.5);
    return hit.z < -1.4 ? vec4(0.0) : seen(middle + vec2(dot(hit, across), dot(hit, down)) / vec2(aspect, 1.0));
}
)", effect.code,
                   "\nvoid main() { color = effect(uv); }"});
}

std::string transitionShader(const render::TransitionEntry& transition) {
    return joined({kHeader, kTools, kCloud, R"(
uniform sampler2D before, after;
uniform float progress;
vec4 from(vec2 p) { return texture(before, p); }
vec4 to(vec2 p) { return texture(after, p); }
vec4 both(vec2 p, float part) { return mix(from(p), to(p), part); }
float eased(float t) { return t < 0.5 ? 4.0 * t * t * t : 1.0 - 4.0 * (1.0 - t) * (1.0 - t) * (1.0 - t); }
float swell() { return max(sin(3.14159265 * progress), 0.0); }
vec2 spot(vec2 p) { return (p - 0.5) * vec2(aspect, 1.0); }
vec2 back(vec2 p) { return p / vec2(aspect, 1.0) + 0.5; }
vec2 folded(vec2 p) { return 1.0 - abs(1.0 - mod(p, 2.0)); }
vec2 turned(vec2 p, float angle, float zoom) {
    vec2 q = spot(p) * zoom;
    return back(vec2(q.x * cos(angle) - q.y * sin(angle), q.x * sin(angle) + q.y * cos(angle)));
}
// The ray from the eye, 1.6 canvas heights away, meets a picture that stands turned beside and behind its place.
vec3 card(vec2 p, float angle, float aside, float away) {
    const float kEye = 1.6;
    vec3 normal = vec3(sin(angle), 0.0, -cos(angle)), along = vec3(cos(angle), 0.0, sin(angle)), ray = vec3(spot(p), kEye);
    vec3 middle = vec3(aside, 0.0, kEye + away);
    float facing = dot(ray, normal);
    if (facing >= -0.01) return vec3(-1.0);
    vec3 hit = ray * dot(middle, normal) / facing - middle;
    vec2 q = vec2(dot(hit, along) / aspect, hit.y) + 0.5, inside = step(vec2(-0.0005), q) * step(q, vec2(1.0005));
    return vec3(clamp(q, 0.0, 1.0), inside.x * inside.y > 0.5 ? 0.45 + 0.55 * cos(angle) : -1.0);
}
)", transition.code, "\nvoid main() { color = transition(uv); }"});
}

// A word or a letter of a text, cut out of its picture.
std::string pieceShader() {
    return joined({kHeader, R"(
uniform sampler2D picture;
uniform vec4 part;  // left, top, width, height
uniform float opacity, shown, split, dissolved;
uniform vec2 blur, slip, squares, grains;  // in parts of the piece; grains: how many fit
uniform vec4 flash;                        // a color, and how much of it
vec4 seen(vec2 place, float level) {
    vec2 p = part.xy + place * part.zw;
    vec2 inside = step(part.xy, p) * step(p, part.xy + part.zw);
    return textureLod(picture, p, level) * inside.x * inside.y;
}
vec4 torn(vec2 place, float level) {
    vec4 middle = seen(place, level);
    if (split == 0.0) return middle;
    vec4 left = seen(place - vec2(split, 0.0), level), right = seen(place + vec2(split, 0.0), level);
    return vec4(left.r, middle.g, right.b, max(middle.a, max(left.a, right.a)));
}
void main() {
    if (uv.x > shown) { color = vec4(0.0); return; }
    if (dissolved > 0.0) {
        vec3 q = fract(vec3(floor(uv * grains).xyx + part.x * 97.0) * 0.1031);
        q += dot(q, q.yzx + 33.33);
        if (fract((q.x + q.y) * q.z) < dissolved) { color = vec4(0.0); return; }
    }
    vec2 from = uv - slip;
    if (squares.x > 0.0) from = 0.5 + (floor((from - 0.5) / squares) + 0.5) * squares;
    vec4 sum = vec4(0.0);
    int count = blur.x > 0.0 ? 16 : 1;
    for (int i = 0; i < count; i++) {
        float r = count == 1 ? 0.0 : sqrt((float(i) + 0.5) / 16.0), a = float(i) * 2.39996;
        sum += torn(from + vec2(cos(a), sin(a)) * r * blur, count == 1 ? 0.0 : 1.0);
    }
    color = sum / float(count);
    color = vec4(mix(color.rgb, flash.rgb * color.a, flash.a), color.a) * opacity;
})"});
}

// One copy of a shape: fill, glow and line, from the distance to its outline.
namespace {

// The lines around an area, one texel each, and how far a place is from them: less than 0 inside.
std::string areaTools() {
    return joined({"const int kWide = ", std::to_string(Texture::kNumbersWide), R"(;
uniform highp sampler2D edges;
uniform int areaFrom, areaCount;
vec4 number(int i) { return texelFetch(edges, ivec2(i % kWide, i / kWide), 0); }

float toArea(vec2 p) {
    float nearest = 1e6, side = 1.0;
    for (int i = areaFrom; i < areaFrom + areaCount; i++) {
        vec4 ends = number(i);
        vec2 last = ends.xy, here = ends.zw, edge = last - here, w = p - here;
        vec2 away = w - edge * clamp(dot(w, edge) / max(dot(edge, edge), 1e-12), 0.0, 1.0);
        nearest = min(nearest, dot(away, away));
        bvec3 crossed = bvec3(p.y >= here.y, p.y < last.y, edge.x * w.y > edge.y * w.x);
        if (all(crossed) || !any(crossed)) side = -side;
    }
    return side * sqrt(nearest);
}
)"});
}

}  // namespace

std::string maskShader() {
    return joined({kHeader, areaTools(), R"(
uniform vec4 maskPlace;  // as in layerShader()
uniform float shape;     // width by height of the picture
void main() {
    vec2 p = (uv * 2.0 - 1.0 - maskPlace.xy) * vec2(shape, 1.0);
    float s = sin(maskPlace.w), k = cos(maskPlace.w), much = max(maskPlace.z, 0.01);
    float d = toArea(vec2(p.x * k + p.y * s, -p.x * s + p.y * k) / much) * much;
    // From -1 to 1, half the height of the picture each way, in two bytes: one is too coarse for a sharp edge.
    float whole = floor(clamp(d * 0.5 + 0.5, 0.0, 1.0) * 65535.0 + 0.5), high = floor(whole / 256.0);
    color = vec4(high / 255.0, (whole - high * 256.0) / 255.0, 0.0, 1.0);
})"});
}

std::string shapeShader() {
    return joined({kHeader, areaTools(), R"(
uniform vec2 extent;            // half the size of the picture, in canvas heights
// Lines from one point to another: those around what is filled, one texel each, and those that are drawn, with a second
// texel for how far along the outline their ends are. Only those that matter for this band of the picture.
uniform int lineFrom, lineCount, fill;  // fill: as timeline::Fill
uniform bool hasArea, hasLine;
uniform vec4 first, second, strokeColor;
uniform vec2 direction;         // of the gradient
uniform float stroke, dash, glow, glowReach;

// To the middle of the line, and how far along it that is.
vec2 toLine(vec2 p) {
    vec2 best = vec2(1e6, 0.0);
    for (int i = 0; i < lineCount; i++) {
        vec4 ends = number(lineFrom + 2 * i);
        vec2 edge = ends.zw - ends.xy, w = p - ends.xy;
        float t = clamp(dot(w, edge) / max(dot(edge, edge), 1e-12), 0.0, 1.0);
        vec2 away = w - edge * t;
        float d = dot(away, away);
        if (d < best.x) {
            vec4 along = number(lineFrom + 2 * i + 1);
            best = vec2(d, mix(along.x, along.y, t));
        }
    }
    return vec2(sqrt(best.x), best.y);
}

vec4 over(vec4 top, vec4 under) { return top + under * (1.0 - top.a); }
vec4 ink(vec4 c, float amount) { return vec4(c.rgb, 1.0) * c.a * amount; }

void main() {
    vec2 p = (uv * 2.0 - 1.0) * extent;
    float pixel = max(fwidth(p.y), 1e-6), nearest = 1e6;
    color = vec4(0.0);
    if (hasArea) {
        float d = toArea(p);
        nearest = d;
        vec4 c = first;
        vec2 inside = extent - glowReach * glow - stroke * 0.5;
        if (fill == 2) c = mix(first, second, clamp(0.5 + 0.5 * dot(p, direction) / dot(abs(direction), inside), 0.0, 1.0));
        else if (fill == 3) c = mix(first, second, clamp(length(p / inside), 0.0, 1.0));
        color = ink(c, clamp(0.5 - d / pixel, 0.0, 1.0));
    }
    if (hasLine) {
        vec2 found = toLine(p);
        float radius = stroke * 0.5, d = found.x - radius;
        if (dash > 0.0) {
            float beside = abs(mod(found.y, dash * 2.0) - dash) - max(dash * 0.5 - radius, 0.0);
            d = length(vec2(max(beside, 0.0), found.x)) - min(radius, dash * 0.5);
        }
        nearest = min(nearest, d);
        color = over(ink(strokeColor, clamp(0.5 - d / pixel, 0.0, 1.0)), color);
    }
    if (glow > 0.0) {
        float far = clamp(max(nearest, 0.0) / (glowReach * glow), 0.0, 1.0);
        color = over(color, ink(hasLine ? strokeColor : first, 0.75 * (1.0 - far) * (1.0 - far)));
    }
})"});
}

}  // namespace kortavo::gl
