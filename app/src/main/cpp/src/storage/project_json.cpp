#include "storage/project_json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>
#include <type_traits>

#include "base/text.h"

namespace kortavo::storage {
namespace {

using namespace timeline;
using Json = nlohmann::json;

constexpr size_t kMostDrawn = 2000;
constexpr float kMostMark = 3;  // times what a way to show the word being said has
constexpr Micros kLongest = 24 * 3600 * kSecond;
constexpr Micros kFarthest = 1000 * kLongest;  // any time in a file: with more, sums of times would overflow
constexpr int kLargestSide = 1 << 16;          // of a video or a picture, in pixels
constexpr float kLeastSpotSize = 0.001f;
constexpr int kMostStyles = 1 << 30;            // ever kept, by their numbers
constexpr uint32_t kLargestId = 1u << 31;      // so that there are always new ones

// Every struct has one list of its fields, `describe`, that is used in both directions: Writer and Reader take the same
// calls. A new field is one line there.
class Writer {
public:
    explicit Writer(Json& json) : json_(json) {}

    template <typename T>
    void operator()(const char* name, const T& value) {
        json_[name] = write(value);
    }

    template <typename T>
    static Json write(const T& value);

private:

    Json& json_;
};

class Reader {
public:
    explicit Reader(const Json& json) : json_(json) {}

    template <typename T>
    void operator()(const char* name, T& value) {
        if (!json_.is_object()) return;
        if (const auto found = json_.find(name); found != json_.end()) read(*found, value);
    }

    template <typename T>
    static void read(const Json& json, T& value);

private:
    const Json& json_;
};

template <typename Fields, typename T>
concept Is = std::is_same_v<std::remove_const_t<Fields>, T>;

// ---------------------------------------------------------------- the fields

template <typename V> void describe(V& v, Is<Keyframe> auto& k) { v("at", k.at); v("value", k.value); v("easing", k.easing); v("turn", k.bend.turn); v("in", k.bend.in); v("out", k.bend.out); }
template <typename V> void describe(V& v, Is<Easing> auto& e) { v("kind", e.kind); v("x1", e.x1); v("y1", e.y1); v("x2", e.x2); v("y2", e.y2); }
template <typename V> void describe(V& v, Is<Point> auto& p) { v("x", p.x); v("y", p.y); }
template <typename V> void describe(V& v, Is<Crop> auto& c) { v("left", c.left); v("top", c.top); v("right", c.right); v("bottom", c.bottom); }
template <typename V> void describe(V& v, Is<Styled> auto& s) { v("id", s.id); v("amount", s.amount); }
template <typename V> void describe(V& v, Is<StyledOf<Animated>> auto& s) { v("id", s.id); v("amount", s.amount); }
template <typename V> void describe(V& v, Is<TimedWord> auto& w) { v("text", w.text); v("start", w.start); v("end", w.end); }
template <typename V> void describe(V& v, Is<EffectContent> auto&) { (void)v; }

template <typename V>
void describe(V& v, Is<Transform> auto& t) {
    v("x", t.x); v("y", t.y); v("scale", t.scale); v("rotation", t.rotation); v("opacity", t.opacity);
    v("tiltX", t.tiltX); v("tiltY", t.tiltY); v("z", t.z); v("onScreen", t.onScreen); v("blur", t.blur); v("flipX", t.flipX); v("flipY", t.flipY);
    v("stretchX", t.stretchX); v("stretchY", t.stretchY); v("slantX", t.slantX); v("slantY", t.slantY);
}

template <typename V>
void describe(V& v, Is<AdjustmentsOf<Animated>> auto& a) {
    v("exposure", a.exposure); v("contrast", a.contrast); v("saturation", a.saturation); v("temperature", a.temperature);
    v("tint", a.tint); v("highlights", a.highlights); v("shadows", a.shadows); v("fade", a.fade);
    v("vignette", a.vignette); v("sharpness", a.sharpness); v("grain", a.grain);
}

template <typename V> void describe(V& v, Is<TonePoint> auto& p) { v("x", p.x); v("y", p.y); }
template <typename V> void describe(V& v, Is<HueShiftOf<Animated>> auto& h) { v("hue", h.hue); v("saturation", h.saturation); v("lightness", h.lightness); }
template <typename V> void describe(V& v, Is<GradingOf<Animated>> auto& g) { v("lut", g.lut); v("lutAmount", g.lutAmount); v("curves", g.curves); v("hues", g.hues); }

template <typename V>
void describe(V& v, Is<MaskOf<Animated>> auto& m) {
    v("shape", m.shape); v("x", m.x); v("y", m.y); v("size", m.size); v("rotation", m.rotation); v("feather", m.feather); v("inverted", m.inverted); v("path", m.path);
}

template <typename V>
void describe(V& v, Is<ChromaKeyOf<Animated>> auto& c) {
    v("on", c.on); v("method", c.method); v("color", c.color); v("more", c.more); v("reach", c.reach); v("softness", c.softness); v("light", c.light);
    v("black", c.black); v("white", c.white); v("shrink", c.shrink); v("feather", c.feather); v("spill", c.spill); v("keep", c.keep);
}

template <typename V>
void describe(V& v, Is<CutOutOf<Animated>> auto& c) { v("on", c.on); v("inverted", c.inverted); v("shrink", c.shrink); v("feather", c.feather); }

template <typename V>
void describe(V& v, Is<Motion> auto& m) { v("in", m.in); v("out", m.out); v("loop", m.loop); v("inTime", m.inTime); v("outTime", m.outTime); v("blur", m.blur); }

template <typename V>
void describe(V& v, Is<Timing> auto& t) { v("by", t.by); v("rate", t.rate); v("every", t.every); v("lasts", t.lasts); v("shift", t.shift); v("points", t.points); }

template <typename V>
void describe(V& v, Is<EffectUse> auto& e) {
    v("id", e.id); v("on", e.on); v("amount", e.amount); v("dials", e.dials); v("color", e.color); v("from", e.from); v("to", e.to); v("timing", e.timing);
}

template <typename V>
void describe(V& v, Is<SolidOf<Animated>> auto& s) {
    v("depth", s.depth); v("taper", s.taper); v("shade", s.shade); v("side", s.side); v("back", s.back); v("sideColor", s.sideColor); v("backColor", s.backColor);
}

template <typename V>
void describe(V& v, Is<Look> auto& l) {
    v("transform", l.transform); v("crop", l.crop); v("adjust", l.adjust); v("grading", l.grading); v("filter", l.filter); v("effects", l.effects);
    v("mask", l.mask); v("chroma", l.chroma); v("cutOut", l.cutOut); v("solid", l.solid); v("blend", l.blend); v("motion", l.motion);
}

template <typename V>
void describe(V& v, Is<SpeedPoint> auto& p) { v("at", p.at); v("speed", p.speed); }

template <typename V>
void describe(V& v, Is<MediaContent> auto& m) {
    v("asset", m.asset); v("sourceStart", m.sourceStart); v("speed", m.speed); v("curve", m.curve); v("keepPitch", m.keepPitch); v("frozen", m.frozen); v("steady", m.steady); v("smooth", m.smooth);
}

template <typename V>
void describe(V& v, Is<TextStyle> auto& s) {
    v("font", s.font); v("size", s.size); v("bold", s.bold); v("italic", s.italic); v("uppercase", s.uppercase); v("color", s.color);
    v("outline", s.outline); v("outlineColor", s.outlineColor); v("shadow", s.shadow); v("box", s.box); v("highlight", s.highlight);
    v("markCorner", s.markCorner); v("markSize", s.markSize); v("markLine", s.markLine);
    v("align", s.align); v("lineSpacing", s.lineSpacing); v("shadowColor", s.shadowColor); v("second", s.second); v("glow", s.glow); v("glowColor", s.glowColor);
}

template <typename V>
void describe(V& v, Is<TextContent> auto& t) { v("text", t.text); v("style", t.style); v("karaoke", t.karaoke); v("words", t.words); }

template <typename V>
void describe(V& v, Is<Contour> auto& c) { v("closed", c.closed); v("nodes", c.nodes); }

template <typename V>
void describe(V& v, Is<ShapeContent> auto& s) {
    v("outline", s.outline); v("dials", s.dials); v("drawn", s.drawn); v("path", s.path); v("width", s.width); v("height", s.height); v("corner", s.corner);
    v("fill", s.fill); v("color", s.color); v("second", s.second); v("gradient", s.gradient);
    v("stroke", s.stroke); v("strokeColor", s.strokeColor); v("trimFrom", s.trimFrom); v("trimTo", s.trimTo); v("trimShift", s.trimShift); v("dash", s.dash);
    v("glow", s.glow); v("copies", s.copies); v("stepX", s.stepX); v("stepY", s.stepY); v("stepTurn", s.stepTurn); v("stepScale", s.stepScale);
    v("stepOpacity", s.stepOpacity); v("around", s.around);
}

template <typename V>
void describe(V& v, Is<BackdropContent> auto& b) {
    v("pattern", b.pattern); v("first", b.first); v("second", b.second); v("third", b.third); v("dials", b.dials); v("zoom", b.zoom); v("turn", b.turn);
    v("line", b.line); v("glow", b.glow); v("warp", b.warp); v("bend", b.bend); v("bendSize", b.bendSize); v("speed", b.speed); v("start", b.start);
}

template <typename V> void describe(V& v, Is<BackdropStyle> auto& s) { v("id", s.id); v("name", s.name); v("content", s.content); }
template <typename V> void describe(V& v, Is<BackdropShelf> auto& s) { v("lastId", s.lastId); v("styles", s.styles); }

template <typename V>
void describe(V& v, Is<ModelContent> auto& m) {
    v("form", m.form); v("asset", m.asset); v("picture", m.picture); v("color", m.color); v("width", m.width); v("height", m.height); v("depth", m.depth); v("shine", m.shine);
}

template <typename V>
void describe(V& v, Is<CameraContent> auto& c) {
    v("x", c.x); v("y", c.y); v("depth", c.depth); v("z", c.z); v("orbitX", c.orbitX); v("orbitY", c.orbitY); v("lookX", c.lookX); v("lookY", c.lookY); v("roll", c.roll); v("lens", c.lens);
    v("focus", c.focus); v("soften", c.soften); v("fog", c.fog); v("fogColor", c.fogColor);
    v("lightTurn", c.lightTurn); v("lightHeight", c.lightHeight); v("ambience", c.ambience);
}

template <typename V>
void describe(V& v, Is<GroupContent> auto& g) { v("name", g.name); v("start", g.start); v("tracks", g.tracks); }

template <typename V>
void describe(V& v, Is<VoiceCare> auto& c) { v("noise", c.noise); v("bass", c.bass); v("middle", c.middle); v("treble", c.treble); v("even", c.even); }

template <typename V>
void describe(V& v, Is<Sound> auto& s) {
    v("volume", s.volume); v("fadeIn", s.fadeIn); v("fadeOut", s.fadeOut); v("muted", s.muted); v("duck", s.duck); v("care", s.care); v("beats", s.beats);
}

template <typename V>
void describe(V& v, Is<Spot> auto& s) { v("x", s.x); v("y", s.y); v("size", s.size); v("turn", s.turn); }

template <typename V>
void describe(V& v, Is<Pin> auto& p) {
    v("target", p.target); v("clip", p.clip); v("from", p.from); v("place", p.place); v("size", p.size); v("turn", p.turn); v("hides", p.hides); v("calm", p.calm);
}

template <typename V>
void describe(V& v, Is<Target> auto& t) { v("id", t.id); v("name", t.name); v("width", t.width); v("height", t.height); v("path", t.path); }

template <typename V>
void describe(V& v, Is<Clip> auto& c) {
    v("id", c.id); v("start", c.start); v("duration", c.duration); v("content", c.content); v("look", c.look); v("sound", c.sound);
    v("transition", c.transition); v("transitionTime", c.transitionTime); v("locked", c.locked); v("follow", c.follow); v("pin", c.pin);
}

template <typename V>
void describe(V& v, Is<Cutout> auto& c) { v("path", c.path); v("from", c.from); v("to", c.to); }

template <typename V>
void describe(V& v, Is<Asset> auto& a) {
    v("id", a.id); v("kind", a.kind); v("path", a.path); v("name", a.name); v("duration", a.duration); v("width", a.width);
    v("height", a.height); v("hasAudio", a.hasAudio); v("reversedOf", a.reversedOf); v("reversedStart", a.reversedStart); v("motion", a.motion); v("targets", a.targets); v("cutouts", a.cutouts);
}

template <typename V>
void describe(V& v, Is<Track> auto& t) { v("id", t.id); v("kind", t.kind); v("hidden", t.hidden); v("muted", t.muted); v("locked", t.locked); v("language", t.language); v("clips", t.clips); }

template <typename V>
void describe(V& v, Is<Canvas> auto& c) { v("ratioWidth", c.ratioWidth); v("ratioHeight", c.ratioHeight); v("background", c.background); v("fill", c.fill); v("blur", c.blur); v("asFirst", c.asFirst); }

template <typename V>
void describe(V& v, Is<Project> auto& p) {
    v("name", p.name); v("canvas", p.canvas); v("linked", p.linked); v("markers", p.markers); v("nextId", p.nextId); v("assets", p.assets); v("tracks", p.tracks);
}

// ---------------------------------------------------------------- values

template <typename T> struct IsVector : std::false_type {};
template <typename T> struct IsVector<std::vector<T>> : std::true_type {};
template <typename T> struct IsArray : std::false_type {};
template <typename T, size_t size> struct IsArray<std::array<T, size>> : std::true_type {};

// The order of Content's kinds; the names are what the file has.
constexpr const char* kContentNames[] = {"media", "text", "shape", "backdrop", "effect", "model", "camera", "group"};
static_assert(std::size(kContentNames) == std::variant_size_v<Content>);

// The last value of each enum that a file may hold: anything over it is not one.
constexpr int lastOf(Easing::Kind) { return static_cast<int>(Easing::Kind::Glide); }
constexpr int lastOf(Bend::Turn) { return static_cast<int>(Bend::Turn::Free); }
constexpr int lastOf(Fill) { return static_cast<int>(Fill::Radial); }
constexpr int lastOf(MaskShape) { return static_cast<int>(MaskShape::Free); }
constexpr int lastOf(KeyMethod) { return static_cast<int>(KeyMethod::Exact); }
constexpr int lastOf(Rhythm) { return static_cast<int>(Rhythm::Points); }
constexpr int lastOf(Blend) { return static_cast<int>(Blend::Lighten); }
constexpr int lastOf(SolidSide) { return static_cast<int>(SolidSide::Neon); }
constexpr int lastOf(SolidBack) { return static_cast<int>(SolidBack::Empty); }
constexpr int lastOf(Align) { return static_cast<int>(Align::Right); }
constexpr int lastOf(Karaoke) { return static_cast<int>(Karaoke::Rubber); }
constexpr int lastOf(AssetKind) { return static_cast<int>(AssetKind::Lut); }
constexpr int lastOf(Follow) { return static_cast<int>(Follow::Never); }
constexpr int lastOf(TrackKind) { return static_cast<int>(TrackKind::Audio); }

template <typename T>
constexpr bool kIsId = std::is_same_v<T, ClipId> || std::is_same_v<T, AssetId> || std::is_same_v<T, TrackId> || std::is_same_v<T, TargetId>;

// Thousands of numbers, so they are written short: three whole ones for each point.
constexpr float kPathScale = 100'000;
constexpr float kMostSpot = 100, kMostSpotTurn = 20'000;  // in heights, and degrees: a file may say anything

Json writePath(const SharedPath& motion) {
    if (!motion) return nullptr;
    Json points = Json::array();
    for (const Shift& shift : motion->points) {
        for (const float value : {shift.x, shift.y, shift.turn}) points.push_back(std::lround(value * kPathScale));
    }
    return {{"from", motion->from}, {"step", motion->step}, {"points", std::move(points)}};
}

void readPath(const Json& json, SharedPath& motion) {
    if (!json.is_object() || !json.contains("points") || !json["points"].is_array()) return;
    MotionPath path;
    Reader reader(json);
    reader("from", path.from);
    reader("step", path.step);
    const Json& points = json["points"];
    if (path.step <= 0 || !std::all_of(points.begin(), points.end(), [](const Json& number) { return number.is_number(); })) return;
    const auto at = [&](size_t i) { return points[i].get<float>() / kPathScale; };
    for (size_t i = 0; i + 2 < points.size(); i += 3) path.points.push_back({at(i), at(i + 1), at(i + 2)});
    if (!path.points.empty()) motion.path = std::make_shared<const MotionPath>(std::move(path));
}

// The same with five for each spot, the last one 1 when it is seen.
Json writeTargetPath(const Shared<TargetPath>& path) {
    if (!path) return nullptr;
    Json spots = Json::array();
    for (const Spot& spot : path->spots) {
        for (const float value : {spot.x, spot.y, spot.size, spot.turn}) spots.push_back(std::lround(value * kPathScale));
        spots.push_back(spot.seen ? 1 : 0);
    }
    return {{"from", path->from}, {"step", path->step}, {"spots", std::move(spots)}};
}

void readTargetPath(const Json& json, Shared<TargetPath>& result) {
    if (!json.is_object() || !json.contains("spots") || !json["spots"].is_array()) return;
    TargetPath path;
    Reader reader(json);
    reader("from", path.from);
    reader("step", path.step);
    const Json& spots = json["spots"];
    if (path.step < kShortestStep || !std::all_of(spots.begin(), spots.end(), [](const Json& number) { return number.is_number(); })) return;
    const auto at = [&](size_t i, float most) { return std::clamp(spots[i].get<float>() / kPathScale, -most, most); };
    for (size_t i = 0; i + 4 < spots.size(); i += 5) path.spots.push_back({at(i, kMostSpot), at(i + 1, kMostSpot), std::max(at(i + 2, kMostSpot), 0.0f), at(i + 3, kMostSpotTurn), spots[i + 4] != 0});
    if (!path.spots.empty()) result.path = std::make_shared<const TargetPath>(std::move(path));
}

// Hundreds of these too: a list, in the order of forEachNumber(), with 1 at the end when it is smooth.
Json writeNode(const Node& node) {
    Json list = Json::array();
    timeline::forEachNumber(const_cast<Node&>(node), [&](const Animated& value) { list.push_back(Writer::write(value)); });
    list.push_back(node.smooth ? 1 : 0);
    return list;
}

template <typename T>
Json Writer::write(const T& value) {
    if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, std::string>) {
        return value;
    } else if constexpr (std::is_enum_v<T>) {
        return static_cast<std::underlying_type_t<T>>(value);
    } else if constexpr (std::is_same_v<T, SharedPath>) {
        return writePath(value);
    } else if constexpr (std::is_same_v<T, Shared<TargetPath>>) {
        return writeTargetPath(value);
    } else if constexpr (std::is_same_v<T, Node>) {
        return writeNode(value);
    } else if constexpr (std::is_same_v<T, Color>) {
        return value.packed();
    } else if constexpr (std::is_same_v<T, Animated>) {
        if (!value.isAnimated()) return value.base();
        return write(value.keys());
    } else if constexpr (IsVector<T>::value || IsArray<T>::value) {
        Json list = Json::array();
        for (const auto& item : value) list.push_back(write(item));
        return list;
    } else if constexpr (std::is_same_v<T, Content>) {
        Json json = std::visit([](const auto& kind) { return write(kind); }, value);
        json["kind"] = kContentNames[value.index()];
        return json;
    } else {
        Json json = Json::object();
        Writer writer(json);
        describe(writer, value);
        return json;
    }
}

// Shapes of the first version had a name and a color.
struct FirstShape {
    std::string_view name, outline;
    float dials[3];
    float corner, stroke;  // with a stroke there is no fill
};
constexpr FirstShape kFirstShapes[] = {
    {"heart", "heart", {}, 0, 0},           {"star", "star", {5, 0.55f, 0}, 0, 0},     {"circle", "ellipse", {1}, 0, 0},        {"ring", "ellipse", {1}, 0, 0.12f},
    {"square", "rectangle", {}, 0.2f, 0},   {"frame", "rectangle", {}, 0.15f, 0.07f},  {"arrow", "arrow", {0.8f, 0.36f}, 0, 0}, {"line", "line", {}, 0, 0.08f},
    {"bubble", "bubble", {-0.35f}, 0.3f, 0}, {"burst", "star", {14, 0.25f, 0}, 0.1f, 0}, {"bolt", "bolt", {}, 0, 0},              {"check", "check", {}, 0, 0.16f},
};

void readFirstShape(const Json& json, ShapeContent& shape) {
    const auto name = json.find("shape");
    if (name == json.end() || !name->is_string()) return;
    for (const FirstShape& first : kFirstShapes) {
        if (first.name != name->get<std::string>()) continue;
        shape.outline = first.outline;
        std::copy(std::begin(first.dials), std::end(first.dials), shape.dials.begin());
        shape.corner = first.corner;
        shape.stroke = first.stroke;
        if (first.stroke > 0) shape.fill = Fill::None;
        shape.strokeColor = shape.color;
    }
}

// A clip had only one effect once.
void readFirstEffect(const Json& json, Look& look) {
    if (!json.is_object() || !json.contains("effect")) return;
    StyledOf<Animated> first;
    Reader::read(json["effect"], first);
    if (!first.id.empty()) look.effects.push_back({.id = first.id, .on = true, .amount = first.amount});
}

// A green screen had only the exact way once, and other numbers to begin with.
void readFirstKey(const Json& json, ChromaKeyOf<Animated>& key) {
    if (!json.is_object() || json.contains("method")) return;
    if (key.on) key.method = KeyMethod::Exact;
    else key = {};
}

// How deep in groups the reader is: a file made by hand could go down for ever.
thread_local int groupsAround = 0;

template <size_t I = 0>
void readContent(const Json& json, const std::string& kind, Content& content) {
    if constexpr (I < std::variant_size_v<Content>) {
        if (kind == kContentNames[I]) {
            const bool isGroup = std::is_same_v<std::variant_alternative_t<I, Content>, GroupContent>;
            if (isGroup && groupsAround >= kDeepestGroup) return;
            groupsAround += isGroup ? 1 : 0;
            Reader::read(json, content.emplace<I>());
            groupsAround -= isGroup ? 1 : 0;
        }
        else readContent<I + 1>(json, kind, content);
    }
}

// As near as T comes to it. Times are Micros, the only numbers with so much room.
template <typename T>
T wholeNumber(const Json& json, T otherwise) {
    if (!json.is_number()) return otherwise;
    const double wanted = json.get<double>();
    if (!std::isfinite(wanted)) return otherwise;
    constexpr bool kIsTime = std::is_same_v<T, Micros>;
    constexpr T kLeast = kIsTime ? static_cast<T>(-kFarthest) : std::numeric_limits<T>::min(), kMost = kIsTime ? static_cast<T>(kFarthest) : std::numeric_limits<T>::max();
    if (wanted <= static_cast<double>(kLeast)) return kLeast;
    if (wanted >= static_cast<double>(kMost)) return kMost;
    return json.get<T>();
}

template <typename T>
void Reader::read(const Json& json, T& value) {
    if constexpr (std::is_same_v<T, bool>) {
        if (json.is_boolean()) value = json.get<bool>();
    } else if constexpr (std::is_floating_point_v<T>) {
        if (json.is_number()) value = json.get<T>();
        if (!std::isfinite(value)) value = 0;
    } else if constexpr (std::is_arithmetic_v<T>) {
        value = wholeNumber(json, value);
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (json.is_string()) value = json.get<std::string>();
    } else if constexpr (kIsId<T>) {
        if (json.is_number_unsigned() && json.get<uint64_t>() <= kLargestId) value = static_cast<T>(json.get<uint32_t>());
    } else if constexpr (std::is_enum_v<T>) {
        if (json.is_number_integer() && json.get<int64_t>() >= 0 && json.get<int64_t>() <= lastOf(T{})) value = static_cast<T>(json.get<int>());
    } else if constexpr (std::is_same_v<T, Color>) {
        if (json.is_number_unsigned()) value = Color::fromPacked(json.get<uint32_t>());
    } else if constexpr (std::is_same_v<T, Animated>) {
        if (json.is_number()) value = Animated(json.get<float>());
        std::vector<Keyframe> keys;
        if (json.is_array()) read(json, keys);
        for (const Keyframe& key : keys) value.addKey(key);
    } else if constexpr (IsArray<T>::value) {
        for (size_t i = 0; json.is_array() && i < std::min(value.size(), json.size()); i++) read(json[i], value[i]);
    } else if constexpr (std::is_same_v<T, Easing>) {
        // Projects of the first version had three easings, by number.
        static constexpr std::string_view kFirstNames[] = {"smooth", "linear", "hold"};
        if (json.is_number_unsigned() && json.get<unsigned>() < 3) value = easingNamed(kFirstNames[json.get<unsigned>()]);
        Reader reader(json);
        describe(reader, value);
    } else if constexpr (IsVector<T>::value) {
        if (!json.is_array()) return;
        value.clear();
        for (const Json& item : json) read(item, value.emplace_back());
    } else if constexpr (std::is_same_v<T, SharedPath>) {
        readPath(json, value);
    } else if constexpr (std::is_same_v<T, Shared<TargetPath>>) {
        readTargetPath(json, value);
    } else if constexpr (std::is_same_v<T, Node>) {
        size_t i = 0;
        timeline::forEachNumber(value, [&](Animated& number) {
            if (json.is_array() && i < json.size()) read(json[i], number);
            i++;
        });
        value.smooth = json.is_array() && json.size() > i && json[i] == 1;
    } else if constexpr (std::is_same_v<T, Content>) {
        if (json.is_object()) {
            const auto kind = json.find("kind");
            readContent(json, kind != json.end() && kind->is_string() ? kind->get<std::string>() : "", value);
            if (auto* shape = std::get_if<ShapeContent>(&value)) readFirstShape(json, *shape);
        }
    } else {
        Reader reader(json);
        describe(reader, value);
        if constexpr (std::is_same_v<T, Look>) readFirstEffect(json, value);
        if constexpr (std::is_same_v<T, ChromaKeyOf<Animated>>) readFirstKey(json, value);
    }
}

// ---------------------------------------------------------------- what the rest of the program relies on

bool isUsable(const Project& project, const Clip& clip) {
    if (clip.start < 0 || clip.start > kLongest || clip.duration < 1 || clip.duration > kLongest) return false;
    const auto isModel = [&](AssetId id) { return project.asset(id)->kind == AssetKind::Model; };
    const auto isPlayed = [&](AssetId id) { return !isModel(id) && project.asset(id)->kind != AssetKind::Lut; };
    if (const auto* model = clip.as<ModelContent>()) {
        if (model->picture != AssetId::None && (project.asset(model->picture) == nullptr || !isPlayed(model->picture))) return false;
        return !model->form.empty() || (project.asset(model->asset) != nullptr && isModel(model->asset));
    }
    const auto* media = clip.as<MediaContent>();
    return media == nullptr || (project.asset(media->asset) != nullptr && isPlayed(media->asset) && media->speed >= 0.01 && media->speed <= 100 && media->sourceStart >= 0);
}

bool fitsTrack(const Clip& clip, TrackKind kind) {
    switch (kind) {
        case TrackKind::Main:
        case TrackKind::Overlay: return clip.as<EffectContent>() == nullptr && clip.as<CameraContent>() == nullptr && clip.as<TextContent>() == nullptr;
        case TrackKind::Effect: return clip.as<EffectContent>() != nullptr || clip.as<CameraContent>() != nullptr;
        case TrackKind::Text:
        case TrackKind::Caption: return clip.as<TextContent>() != nullptr || (kind == TrackKind::Text && clip.as<GroupContent>() != nullptr);
        case TrackKind::Audio: return clip.as<MediaContent>() != nullptr || clip.as<GroupContent>() != nullptr;
    }
    return false;
}

// Ids must be unique, and new ones larger than all.
class Ids {
public:
    explicit Ids(Project& project) : project_(project) {
        uint32_t most = std::min(project.nextId, kLargestId);
        for (const Asset& asset : project.assets) {
            most = std::max(most, static_cast<uint32_t>(asset.id) + 1);
            for (const Target& target : asset.targets) most = std::max(most, static_cast<uint32_t>(target.id) + 1);
        }
        look(project.tracks, most);
        project.nextId = most;
    }

    template <typename Id>
    void makeUnique(Id& id) {
        if (static_cast<uint32_t>(id) == 0 || !seen_.insert(static_cast<uint32_t>(id)).second) id = project_.newId<Id>();
    }

private:
    static void look(const std::vector<Track>& tracks, uint32_t& most) {
        for (const Track& track : tracks) {
            most = std::max(most, static_cast<uint32_t>(track.id) + 1);
            for (const Clip& clip : track.clips) {
                most = std::max(most, static_cast<uint32_t>(clip.id) + 1);
                if (const auto* group = clip.as<GroupContent>()) look(group->tracks, most);
            }
        }
    }

    Project& project_;
    std::set<uint32_t> seen_;
};

void repair(const Project& project, std::vector<Track>& tracks, Ids& ids);

void repair(BackdropContent& backdrop) {
    backdrop.speed = std::clamp(backdrop.speed, 0.0f, kFastestBackdrop);
    backdrop.start = std::clamp<Micros>(backdrop.start, -kLongest, kLongest);
}

void repair(Sound& sound) {
    for (float* part : {&sound.duck, &sound.care.noise, &sound.care.even}) *part = std::clamp(*part, 0.0f, 1.0f);
    for (float* band : {&sound.care.bass, &sound.care.middle, &sound.care.treble}) *band = std::clamp(*band, -VoiceCare::kMostDecibels, VoiceCare::kMostDecibels);
}

void repair(Crop& crop) {
    for (float* side : {&crop.left, &crop.top}) *side = std::clamp(*side, 0.0f, Crop::kMost);
    crop.right = std::clamp(crop.right, 0.0f, Crop::kMost - crop.left);
    crop.bottom = std::clamp(crop.bottom, 0.0f, Crop::kMost - crop.top);
}

void repair(ToneCurve& curve) {
    for (TonePoint& point : curve) point = {std::clamp(point.x, 0.0f, 1.0f), std::clamp(point.y, 0.0f, 1.0f)};
    std::stable_sort(curve.begin(), curve.end(), [](const TonePoint& a, const TonePoint& b) { return a.x < b.x; });
    curve.erase(std::unique(curve.begin(), curve.end(), [](const TonePoint& a, const TonePoint& b) { return b.x - a.x < kLeastToneStep / 2; }), curve.end());
    if (curve.size() > kMostTonePoints) curve.resize(kMostTonePoints);
    if (curve.size() < 2) curve.clear();
}

void repair(MediaContent& media) {
    std::erase_if(media.curve, [](const SpeedPoint& point) { return point.at < -kLongest || point.at > kLongest; });
    media.curve = repaired(std::move(media.curve));
}

void repair(const Project& project, Clip& clip, Ids& ids) {
    repair(clip.sound);
    repair(clip.look.crop);
    GradingOf<Animated>& grading = clip.look.grading;
    if (const Asset* lut = project.asset(grading.lut); lut == nullptr || lut->kind != AssetKind::Lut) grading.lut = AssetId::None;
    for (ToneCurve& curve : grading.curves) repair(curve);
    if (project.target(clip.pin.target) == nullptr) clip.pin = {};
    clip.pin.calm = std::clamp(clip.pin.calm, 0.0f, 1.0f);
    for (float* place : {&clip.pin.from.x, &clip.pin.from.y}) *place = std::clamp(*place, -kMostSpot, kMostSpot);
    clip.pin.from.size = std::clamp(clip.pin.from.size, kLeastSpotSize, kMostSpot);
    clip.pin.from.turn = std::clamp(clip.pin.from.turn, -kMostSpotTurn, kMostSpotTurn);
    if (auto* shape = clip.as<ShapeContent>()) {
        if (shape->drawn.size() > kMostDrawn) shape->drawn.resize(kMostDrawn);
        std::erase_if(shape->path, [nodes = size_t{0}](const Contour& contour) mutable { return contour.nodes.size() < 2 || (nodes += contour.nodes.size()) > kMostNodes; });
    }
    if (auto* backdrop = clip.as<BackdropContent>()) repair(*backdrop);
    if (auto* media = clip.as<MediaContent>()) repair(*media);
    if (auto* group = clip.as<GroupContent>()) {
        group->name = validUtf8(group->name);
        group->start = std::clamp<Micros>(group->start, 0, kLongest);
        repair(project, group->tracks, ids);
    }
    if (clip.look.chroma.more.size() >= kMostKeyColors) clip.look.chroma.more.resize(kMostKeyColors - 1);
    if (clip.look.effects.size() > kMostEffects) clip.look.effects.resize(kMostEffects);
    for (EffectUse& use : clip.look.effects) {
        use.from = std::clamp<Micros>(use.from, 0, kLongest);
        use.to = std::clamp<Micros>(use.to, 0, kLongest);
        timeline::repair(use.timing);
    }
    if (auto* text = clip.as<TextContent>()) {
        text->text = validUtf8(text->text);
        text->style.markCorner = std::clamp(text->style.markCorner, -1.0f, 1.0f);
        text->style.markSize = std::clamp(text->style.markSize, 0.0f, kMostMark);
        text->style.markLine = std::clamp(text->style.markLine, 0.0f, kMostMark);
    }
}

void repair(const Project& project, std::vector<Track>& tracks, Ids& ids) {
    std::stable_sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) { return a.kind < b.kind; });
    if (tracks.empty() || tracks.front().kind != TrackKind::Main) tracks.insert(tracks.begin(), Track{});
    // Edits look for main clips on the first track alone.
    for (size_t i = 1; i < tracks.size() && tracks[i].kind == TrackKind::Main; i++) tracks[i].kind = TrackKind::Overlay;
    for (Track& track : tracks) {
        ids.makeUnique(track.id);
        std::erase_if(track.clips, [&](const Clip& clip) { return !isUsable(project, clip) || !fitsTrack(clip, track.kind); });
        std::stable_sort(track.clips.begin(), track.clips.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
        Micros end = 0;
        for (Clip& clip : track.clips) {
            ids.makeUnique(clip.id);
            clip.start = track.kind == TrackKind::Main ? end : std::max(clip.start, end);
            end = clip.end();
            repair(project, clip, ids);
        }
    }
}

void repair(Project& project) {
    project.canvas.ratioWidth = std::clamp(project.canvas.ratioWidth, 1, 100);
    project.canvas.ratioHeight = std::clamp(project.canvas.ratioHeight, 1, 100);
    std::erase_if(project.markers, [](Micros time) { return time < 0; });
    std::sort(project.markers.begin(), project.markers.end());
    project.markers.erase(std::unique(project.markers.begin(), project.markers.end()), project.markers.end());
    for (Asset& asset : project.assets) {
        asset.width = std::clamp(asset.width, 0, kLargestSide);
        asset.height = std::clamp(asset.height, 0, kLargestSide);
        asset.duration = std::clamp<Micros>(asset.duration, 0, kLongest);
        std::erase_if(asset.targets, [](const Target& target) { return target.id == TargetId::None || !target.path; });
        std::erase_if(asset.cutouts, [](const Cutout& cutout) { return cutout.path.empty() || cutout.from < 0 || cutout.to < cutout.from; });
        for (Target& target : asset.targets) {
            target.name = validUtf8(target.name);
            target.width = std::clamp(target.width, kLeastSpotSize, kMostSpot);
            target.height = std::clamp(target.height, kLeastSpotSize, kMostSpot);
        }
    }
    Ids ids(project);
    repair(project, project.tracks, ids);
}

}  // namespace

std::string toJson(const Project& project) {
    Json json;
    Writer writer(json);
    writer("version", kProjectVersion);
    describe(writer, project);
    return json.dump(1, ' ', false, Json::error_handler_t::replace);
}

Status fromJson(std::string_view text, Project& project) {
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object() || !json.contains("tracks")) return Status::failure("This is not a project file, or it is damaged");
    // Read only as far as it is understood, the next save would lose the rest of it, and its files would be cleared away.
    if (const auto version = json.find("version"); version != json.end() && version->is_number() && version->get<double>() > kProjectVersion) {
        return Status::failure("This project was made with a newer Kortavo. Update the app to open it");
    }
    Project read;
    Reader reader(json);
    describe(reader, read);
    repair(read);
    project = std::move(read);
    return Status::success();
}

std::string nameIn(std::string_view text) {
    const Json json = Json::parse(text, nullptr, false);
    const auto name = json.is_object() ? json.find("name") : json.end();
    return name != json.end() && name->is_string() ? validUtf8(name->get<std::string>()) : "";
}

std::string toJson(const BackdropShelf& shelf) {
    Json json;
    Writer writer(json);
    describe(writer, shelf);
    return json.dump(1, ' ', false, Json::error_handler_t::replace);
}

Status fromJson(std::string_view text, BackdropShelf& shelf) {
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object()) return Status::failure("These are no backgrounds, or the file is damaged");
    BackdropShelf read;
    Reader reader(json);
    describe(reader, read);
    // Each needs a number of its own.
    std::set<int> known;
    std::erase_if(read.styles, [&known](const BackdropStyle& style) { return style.id <= 0 || style.id > kMostStyles || !known.insert(style.id).second; });
    read.lastId = std::clamp(read.lastId, known.empty() ? 0 : *known.rbegin(), kMostStyles);
    for (BackdropStyle& style : read.styles) {
        style.name = validUtf8(style.name);
        repair(style.content);
    }
    shelf = std::move(read);
    return Status::success();
}

}  // namespace kortavo::storage
