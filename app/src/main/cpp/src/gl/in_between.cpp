#include "gl/in_between.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "gl/shaders.h"

namespace kortavo::gl {
namespace {

constexpr int kFinest = 480, kCoarsest = 24;  // pixels of the longer side in which movement is looked for
constexpr int kLeast = 240;
constexpr int kCanvasPart = 3;                // it is looked for this much more coarsely than the canvas is

// Plain textures hold 8 bits, which is too little for a place. So two of them make one number, and what lies between four
// texels is worked out here and not by the chip.
constexpr std::string_view kNumbers = R"(
vec4 written(vec2 way) {
    vec2 number = clamp(floor(way * 65535.0 + 32768.5), 0.0, 65535.0), high = floor(number / 256.0);
    return vec4(high.x, number.x - high.x * 256.0, high.y, number.y - high.y * 256.0) / 255.0;
}
vec2 read(vec4 texel) {
    vec4 bytes = floor(texel * 255.0 + 0.5);
    return (bytes.xz * 256.0 + bytes.yw - 32768.0) / 65535.0;
}
vec2 wayNear(sampler2D ways, ivec2 at) { return read(texelFetch(ways, clamp(at, ivec2(0), textureSize(ways, 0) - 1), 0)); }
vec2 wayAt(sampler2D ways, vec2 p) {
    vec2 place = p * vec2(textureSize(ways, 0)) - 0.5, part = fract(place);
    ivec2 at = ivec2(floor(place));
    return mix(mix(wayNear(ways, at), wayNear(ways, at + ivec2(1, 0)), part.x), mix(wayNear(ways, at + ivec2(0, 1)), wayNear(ways, at + ivec2(1, 1)), part.x), part.y);
}
)";

// Many pixels become one, without leaving any out.
std::string shrinkShader() { return joined({kHeader, R"(
uniform sampler2D picture;
uniform vec2 pixel;  // of the smaller one
void main() {
    vec3 sum = vec3(0.0);
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) sum += texture(picture, uv + (vec2(x, y) - 1.5) / 4.0 * pixel).rgb;
    color = vec4(sum / 16.0, 1.0);
})"}); }

// Begins with the ways of the smaller picture, takes the one after which both look most alike, and leads it on to where the
// differences vanish (Lucas and Kanade).
std::string findShader() { return joined({kHeader, kNumbers, R"(
uniform sampler2D from, to, known;
uniform vec2 pixel;
uniform int hasKnown;
float gray(sampler2D picture, vec2 p) { return dot(texture(picture, p).rgb, vec3(0.3, 0.55, 0.15)); }
float unlike(vec2 way) {
    float sum = 0.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec2 p = uv + vec2(x, y) * pixel * 1.5;
        vec3 apart = abs(texture(from, p).rgb - texture(to, p + way).rgb);
        sum += apart.r + apart.g + apart.b;
    }
    // Where two ways are as good, the shorter one: skies and walls stay.
    return sum / 27.0 + 0.00005 * length(way / pixel);
}
void main() {
    vec2 best = vec2(0.0);
    float least = unlike(best);
    if (hasKnown == 1) {
        ivec2 at = ivec2(uv * vec2(textureSize(known, 0)));
        for (int i = 0; i < 5; i++) {
            vec2 way = wayNear(known, at + ivec2(i == 1 ? 1 : i == 2 ? -1 : 0, i == 3 ? 1 : i == 4 ? -1 : 0));
            float now = unlike(way);
            if (now < least) least = now, best = way;
        }
    } else {
        for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) {
            vec2 way = vec2(x, y) * pixel;
            float now = unlike(way);
            if (now < least) least = now, best = way;
        }
    }
    float grays[25];
    vec2 slopes[25];
    vec3 slope = vec3(0.0);  // xx, yy, xy
    for (int i = 0; i < 25; i++) {
        vec2 p = uv + vec2(i % 5 - 2, i / 5 - 2) * pixel;
        grays[i] = gray(from, p);
        slopes[i] = 0.5 * vec2(gray(from, p + vec2(pixel.x, 0.0)) - gray(from, p - vec2(pixel.x, 0.0)), gray(from, p + vec2(0.0, pixel.y)) - gray(from, p - vec2(0.0, pixel.y)));
        slope += vec3(slopes[i] * slopes[i], slopes[i].x * slopes[i].y);
    }
    slope.xy += 0.00002;
    float whole = slope.x * slope.y - slope.z * slope.z;
    vec2 way = best;
    for (int turn = 0; turn < 3; turn++) {
        vec2 off = vec2(0.0);
        for (int i = 0; i < 25; i++) off += slopes[i] * (gray(to, uv + vec2(i % 5 - 2, i / 5 - 2) * pixel + way) - grays[i]);
        way -= clamp(vec2(slope.y * off.x - slope.z * off.y, slope.x * off.y - slope.z * off.x) / whole, -1.0, 1.0) * pixel;
    }
    color = written(unlike(way) < least ? way : best);
})"}); }

// Of nine neighbours the way that is most like the others: single mistakes are gone, and edges stay.
std::string calmShader() { return joined({kHeader, kNumbers, R"(
uniform sampler2D ways;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec2 near[9];
    for (int i = 0; i < 9; i++) near[i] = wayNear(ways, at + ivec2(i % 3 - 1, i / 3 - 1));
    vec2 best = near[4];
    float least = 1e9;
    for (int i = 0; i < 9; i++) {
        float sum = i == 4 ? -1e-5 : 0.0;
        for (int k = 0; k < 9; k++) sum += distance(near[i], near[k]);
        if (sum < least) least = sum, best = near[i];
    }
    color = written(best);
})"}); }

// Who goes there and back should be where he was. Where hardly anything is, another scene has begun.
std::string trustShader() { return joined({kHeader, kNumbers, R"(
uniform sampler2D onward, back, before, after;
void main() {
    float found = 0.0;
    for (int y = 0; y < 12; y++) for (int x = 0; x < 12; x++) {
        vec2 p = (vec2(x, y) + 0.5) / 12.0, way = wayAt(onward, p), there = p + way;
        vec3 apart = abs(texture(before, p).rgb - texture(after, there).rgb);
        if (length(way + wayAt(back, there)) < 0.012 && max(apart.r, max(apart.g, apart.b)) < 0.12) found += 1.0;
    }
    color = vec4(found / 144.0);
})"}); }

// Looks for the place that has come here by now. Written with 12 bits for each direction, and the last 8 say how sure it is.
constexpr std::string_view kPlaces = R"(
const float kFarthest = 0.25;
vec4 writtenPlace(vec2 way, float sure) {
    vec2 number = clamp(floor((way / kFarthest * 0.5 + 0.5) * 4094.0 + 0.5), 0.0, 4094.0), high = floor(number / 16.0), low = number - high * 16.0;
    return vec4(high, low.x * 16.0 + low.y, floor(sure * 255.0 + 0.5)) / 255.0;
}
vec3 readPlace(vec4 texel) {
    vec4 bytes = floor(texel * 255.0 + 0.5);
    float first = floor(bytes.z / 16.0);
    vec2 number = bytes.xy * 16.0 + vec2(first, bytes.z - first * 16.0);
    return vec3((number / 4094.0 * 2.0 - 1.0) * kFarthest, texel.a);
}
)";

std::string followShader() { return joined({kHeader, kNumbers, kPlaces, R"(
uniform sampler2D own, other;
uniform float part;  // of the way from the own picture that is done
void main() {
    vec2 place = uv;
    for (int i = 0; i < 4; i++) place = uv - part * wayAt(own, place);
    vec2 way = wayAt(own, place), size = vec2(textureSize(own, 0));
    float missed = length((place + part * way - uv) * size), returned = length((way + wayAt(other, place + way)) * size);
    float sure = exp(-0.5 * missed * missed) * exp(-0.35 * returned * returned);
    vec2 beyond = max(abs(place - 0.5) - 0.5, 0.0) * size;
    sure *= exp(-beyond.x - beyond.y);
    color = writtenPlace(place - uv, sure);
})"}); }

std::string mixShader() { return joined({kHeader, kPlaces, R"(
uniform sampler2D before, after, fromBefore, fromAfter, trust;
uniform float part;
vec3 placeAt(sampler2D places) {
    ivec2 last = textureSize(places, 0) - 1;
    vec2 place = uv * vec2(textureSize(places, 0)) - 0.5, among = fract(place);
    ivec2 at = ivec2(floor(place));
    vec3 a = readPlace(texelFetch(places, clamp(at, ivec2(0), last), 0)), b = readPlace(texelFetch(places, clamp(at + ivec2(1, 0), ivec2(0), last), 0));
    vec3 c = readPlace(texelFetch(places, clamp(at + ivec2(0, 1), ivec2(0), last), 0)), d = readPlace(texelFetch(places, clamp(at + ivec2(1, 1), ivec2(0), last), 0));
    return mix(mix(a, b, among.x), mix(c, d, among.x), among.y);
}
void main() {
    if (texelFetch(trust, ivec2(0), 0).r < 0.3) {
        color = part < 0.5 ? texture(before, uv) : texture(after, uv);
        return;
    }
    vec3 first = placeAt(fromBefore), second = placeAt(fromAfter);
    // What only one of them shows, as behind somebody who walks on, comes from that one.
    float a = max(first.z, 0.01) * (1.0 - part), b = max(second.z, 0.01) * part;
    vec4 moved = (texture(before, uv + first.xy) * a + texture(after, uv + second.xy) * b) / (a + b);
    vec4 still = mix(texture(before, uv), texture(after, uv), part);
    color = mix(still, moved, smoothstep(0.02, 0.25, max(first.z, second.z)));
})"}); }

}  // namespace

InBetween::Programs::Programs()
    : shrink(kCanvasVertex, shrinkShader()), find(kCanvasVertex, findShader()), calm(kCanvasVertex, calmShader()), trust(kCanvasVertex, trustShader()),
      follow(kCanvasVertex, followShader()), mix(kCanvasVertex, mixShader()) {}

void InBetween::begin() {
    for (auto& [clip, ways] : ways_) ways.used = false;
}

void InBetween::end() {
    std::erase_if(ways_, [](const auto& entry) { return !entry.second.used; });
}

InBetween::Levels InBetween::shrunk(const Target& picture, int side) {
    Levels levels;
    const Target* larger = &picture;
    const float shape = static_cast<float>(picture.height()) / static_cast<float>(picture.width());
    for (int longest = std::min(side, std::max(picture.width(), picture.height())); longest >= kCoarsest || levels.empty(); longest /= 2) {
        const auto width = static_cast<float>(shape > 1 ? static_cast<float>(longest) / shape : static_cast<float>(longest)), height = width * shape;
        levels.push_back(small_.take(std::max(4, static_cast<int>(std::lround(width))), std::max(4, static_cast<int>(std::lround(height)))));
        const Target& smaller = *levels.back();
        smaller.bind();
        programs_->shrink.use().setTexture("picture", 0, larger->texture()).set("pixel", 1 / static_cast<float>(smaller.width()), 1 / static_cast<float>(smaller.height())).set("upsideDown", 0).draw();
        larger = &smaller;
    }
    return levels;
}

TargetPool::Lent InBetween::find(const Levels& from, const Levels& to) {
    TargetPool::Lent ways;
    for (size_t i = from.size(); i-- > 0;) {
        const Target& picture = *from[i];
        const auto found = small_.take(picture.width(), picture.height());
        found->bind();
        const Program& p = programs_->find.use().setTexture("from", 0, picture.texture()).setTexture("to", 1, to[i]->texture()).setTexture("known", 2, (ways ? *ways : picture).texture());
        p.setInt("hasKnown", ways ? 1 : 0).set("pixel", 1 / static_cast<float>(picture.width()), 1 / static_cast<float>(picture.height())).set("upsideDown", 0).draw();
        ways = small_.take(picture.width(), picture.height());
        ways->bind();
        programs_->calm.use().setTexture("ways", 0, found->texture()).set("upsideDown", 0).draw();
    }
    return ways;
}

TargetPool::Lent InBetween::follow(const Target& own, const Target& other, float part) {
    auto places = small_.take(own.width(), own.height());
    places->bind();
    programs_->follow.use().setTexture("own", 0, own.texture()).setTexture("other", 1, other.texture()).set("part", part).set("upsideDown", 0).draw();
    return places;
}

TargetPool::Lent InBetween::draw(timeline::ClipId clip, const Side& before, const Side& after, float part, int side) {
    if (!programs_) programs_ = std::make_unique<Programs>();
    glDisable(GL_BLEND);
    Ways& ways = ways_[clip];
    ways.used = true;
    if (!ways.onward || ways.before.lock() != before.frame || ways.after.lock() != after.frame) {
        ways.onward.reset();
        ways.back.reset();
        const int finest = std::clamp(side / kCanvasPart, kLeast, kFinest);
        const Levels first = shrunk(before.picture, finest), second = shrunk(after.picture, finest);
        ways.onward = find(first, second);
        ways.back = find(second, first);
        ways.trust = small_.take(1, 1);
        ways.trust->bind();
        // Compared in small, where noise and fine patterns are gone.
        const size_t small = std::min<size_t>(2, first.size() - 1);
        const Program& p = programs_->trust.use().setTexture("onward", 0, ways.onward->texture()).setTexture("back", 1, ways.back->texture());
        p.setTexture("before", 2, first[small]->texture()).setTexture("after", 3, second[small]->texture()).set("upsideDown", 0).draw();
        ways.before = before.frame;
        ways.after = after.frame;
    }
    ways.fromBefore = follow(*ways.onward, *ways.back, part);
    ways.fromAfter = follow(*ways.back, *ways.onward, 1 - part);
    ways.part = part;
    return mix(ways, before.picture.texture(), after.picture.texture(), before.picture.width(), before.picture.height());
}

TargetPool::Lent InBetween::drawAlike(timeline::ClipId clip, GLuint before, GLuint after, int width, int height) {
    glDisable(GL_BLEND);
    return mix(ways_.at(clip), before, after, width, height);
}

TargetPool::Lent InBetween::mix(const Ways& ways, GLuint before, GLuint after, int width, int height) {
    auto made = pool_.take(width, height);
    made->bind();
    const Program& p = programs_->mix.use().setTexture("before", 0, before).setTexture("after", 1, after);
    p.setTexture("fromBefore", 2, ways.fromBefore->texture()).setTexture("fromAfter", 3, ways.fromAfter->texture()).setTexture("trust", 4, ways.trust->texture());
    p.set("part", ways.part).set("upsideDown", 0).draw();
    return made;
}

}  // namespace kortavo::gl
