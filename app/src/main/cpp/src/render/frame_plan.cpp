#include "render/frame_plan.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

#include "base/text.h"
#include "captions/cue_layout.h"
#include "render/frame_painter.h"

namespace kortavo::render {
namespace {

using timeline::Asset;
using timeline::AssetKind;
using timeline::Clip;
using timeline::Project;
using timeline::Track;
using timeline::TrackKind;

constexpr Micros kLastFrame = kSecond / 30;
constexpr int kMostDetail = 4;
constexpr float kSwell = 0.2f;      // how much larger the word being said gets, at most
constexpr float kBodySize = 0.3f;   // of a model at scale 1: about half the width of a tall canvas
constexpr float kMostCloseness = 4;  // up to which pictures are drawn finer when the camera comes near
constexpr Micros kSwellTime = kSecond / 10, kArrival = kSecond / 4, kSlideTime = kSecond * 16 / 100;

// One function for each kind of a variant.
template <typename... Functions>
struct Overloaded : Functions... {
    using Functions::operator()...;
};
template <typename... Functions>
Overloaded(Functions...) -> Overloaded<Functions...>;  // the compiler of the NDK wants to be told

float part(Micros time, Micros of) { return of <= 0 ? 1.0f : static_cast<float>(std::clamp(toSeconds(time) / toSeconds(of), 0.0, 1.0)); }

// How far away a clip is while it comes or goes, 0 in between. Both have room, even in a clip shorter than the two.
struct Coming {
    const EntranceEntry* entry = nullptr;
    Micros passed = 0, time = 0;
    bool leaves = false;

    float away(const Place& place) const {
        // One after another, each with time of its own.
        const bool atOnce = place.of <= 1 || entry->order == Order::Together;
        const Micros each = atOnce ? time : time * 2 / 5, begin = static_cast<Micros>(static_cast<float>(time - each) * turnOf(entry->order, place));
        const float done = part(passed - begin, each);
        return leaves ? done : 1 - done;
    }
};

std::vector<Coming> comingsOf(const Clip& clip, Micros local) {
    const timeline::Motion& motion = clip.look.motion;
    const Micros in = std::min(motion.inTime, clip.duration / 2), out = std::min(motion.outTime, clip.duration / 2);
    std::vector<Coming> comings;
    if (const EntranceEntry* entry = findEntrance(motion.in); entry != nullptr && local < in) comings.push_back({entry, local, in, false});
    if (const EntranceEntry* entry = findEntrance(motion.out); entry != nullptr && clip.duration - local < out) comings.push_back({entry, local - (clip.duration - out), out, true});
    return comings;
}

void poseUnit(const Clip& clip, const std::vector<Coming>& comings, Micros local, Unit unit, const Place& place, Pose& pose) {
    for (const Coming& coming : comings) {
        if (coming.entry->unit == unit) coming.entry->pose(coming.away(place), place, pose);
    }
    const LoopEntry* loop = findLoop(clip.look.motion.loop);
    if (loop != nullptr && loop->unit == unit) loop->pose(static_cast<float>(toSeconds(std::max<Micros>(local, 0))), place.number, pose);
}

bool movesUnits(const Clip& clip, const std::vector<Coming>& comings, Unit unit) {
    const LoopEntry* loop = findLoop(clip.look.motion.loop);
    return (loop != nullptr && loop->unit == unit) || std::any_of(comings.begin(), comings.end(), [unit](const Coming& coming) { return coming.entry->unit == unit; });
}

// The largest size of these proportions inside the canvas, in canvas heights.
void fitInside(Layer& layer, float aspect, float canvasAspect) {
    layer.height = std::min(1.0f, canvasAspect / aspect);
    layer.width = layer.height * aspect;
}

std::vector<timeline::TimedWord> timesOf(const timeline::TextContent& text, const Clip& clip) {
    return text.words.empty() ? captions::spreadWords(text.text, clip.duration) : text.words;
}

int spokenWord(const std::vector<timeline::TimedWord>& words, Micros local) {
    int spoken = -1;
    for (size_t i = 0; i < words.size() && words[i].start <= local; i++) spoken = static_cast<int>(i);
    return spoken;
}

// Letter by letter, the last one a little before the end of the word.
size_t lettersSaid(const timeline::TimedWord& word, Micros local) {
    const auto count = static_cast<float>(characterCount(word.text));
    return static_cast<size_t>(std::ceil(part(local - word.start, std::max<Micros>((word.end - word.start) * 9 / 10, 1)) * count));
}

// The word being said swells, and shrinks when the next one comes.
float swelling(const timeline::TimedWord& word, Micros local) {
    if (local < word.start) return 0;
    const float in = part(local - word.start, kSwellTime), out = part(local - std::max(word.end, word.start + kSwellTime), kSwellTime);
    return in * (2 - in) * (1 - out);
}

// A line that a pen draws while the word begins.
bool isDrawn(timeline::Karaoke karaoke) { return karaoke == timeline::Karaoke::Circled || karaoke == timeline::Karaoke::Squiggle; }

// How far the mark has come, from the word before or along its line, fast at first.
int stepOf(const timeline::TimedWord& word, Micros local) {
    const float left = 1 - part(local - word.start, std::min(kSlideTime, std::max<Micros>(word.end - word.start, 1)));
    return static_cast<int>(std::lround((1 - left * left) * TextSource::kSteps));
}

Saying sayingOf(const timeline::TimedWord& word, size_t letters, Micros local) {
    // Only into the spaces beside it: a long word has less room for each letter.
    const float room = std::min(kSwell, 0.3f / static_cast<float>(std::max<size_t>(letters, 1)));
    return {swelling(word, local), room, static_cast<float>(toSeconds(local - word.start)), static_cast<float>(toSeconds(local - word.end))};
}

// Words that appear when they are said come with the movement of the text then, and not at the beginning.
const EntranceEntry* arrivalOf(const timeline::TextContent& text, const Clip& clip) {
    const EntranceEntry* entrance = findEntrance(clip.look.motion.in);
    return text.karaoke == timeline::Karaoke::OneByOne && entrance != nullptr && entrance->unit != Unit::Whole ? entrance : nullptr;
}

void moveWords(const timeline::TextContent& text, const std::vector<std::string>& words, const std::vector<timeline::TimedWord>& times, const EntranceEntry* arrival, Micros local, std::vector<Pose>& poses) {
    for (size_t i = 0; i < words.size() && i < times.size(); i++) {
        if (const SpokenEntry& way = spokenWay(text.karaoke); way.pose != nullptr) way.pose(sayingOf(times[i], characterCount(words[i]), local), {static_cast<int>(i), static_cast<int>(words.size())}, poses[i]);
        if (arrival != nullptr && arrival->unit == Unit::Words) arrival->pose(1 - part(local - times[i].start, kArrival), {static_cast<int>(i), static_cast<int>(words.size())}, poses[i]);
    }
}

// The letters of a word one after another, once it is said.
void bringLetters(const std::vector<std::string>& words, const std::vector<timeline::TimedWord>& times, const EntranceEntry& arrival, Micros local, std::vector<Pose>& poses) {
    size_t letter = 0;
    for (size_t i = 0; i < words.size(); i++) {
        const auto count = static_cast<int>(characterCount(words[i]));
        for (int n = 0; n < count; n++, letter++) {
            if (i >= times.size()) continue;
            const Place inWord{n, count};
            const Micros begin = times[i].start + static_cast<Micros>(turnOf(arrival.order, inWord) * static_cast<float>(kArrival) / 2);
            arrival.pose(1 - part(local - begin, kArrival), inWord, poses[letter]);
        }
    }
}

// The letters of each word while it is said.
void moveLetters(const std::vector<std::string>& words, const std::vector<timeline::TimedWord>& times, const SpokenEntry& way, Micros local, std::vector<Pose>& poses) {
    size_t letter = 0;
    for (size_t i = 0; i < words.size() && i < times.size(); i++) {
        const auto count = static_cast<int>(characterCount(words[i]));
        const Saying now = sayingOf(times[i], static_cast<size_t>(count), local);
        for (int n = 0; n < count; n++, letter++) way.letter(now, {n, count}, poses[letter]);
    }
}

// Words and letters that move on their own.
void moveUnits(const timeline::TextContent& text, const Clip& clip, std::vector<Coming> comings, Micros local, Stance& layer) {
    const std::vector<std::string> words = wordsOf(text.text);
    const EntranceEntry* arrival = arrivalOf(text, clip);
    if (arrival != nullptr) std::erase_if(comings, [](const Coming& coming) { return !coming.leaves; });
    const auto arrives = [arrival](Unit unit) { return arrival != nullptr && arrival->unit == unit; };
    const auto fill = [&](Unit unit, size_t count, std::vector<Pose>& poses) {
        poses.resize(count);
        for (size_t i = 0; i < count; i++) poseUnit(clip, comings, local, unit, {static_cast<int>(i), static_cast<int>(count)}, poses[i]);
    };
    if (spokenWay(text.karaoke).pose != nullptr || arrives(Unit::Words) || movesUnits(clip, comings, Unit::Words)) {
        fill(Unit::Words, words.size(), layer.words);
        moveWords(text, words, timesOf(text, clip), arrival, local, layer.words);
    }
    const SpokenEntry& way = spokenWay(text.karaoke);
    if (way.letter != nullptr || arrives(Unit::Letters) || movesUnits(clip, comings, Unit::Letters)) {
        size_t count = 0;
        for (const std::string& word : words) count += characterCount(word);
        fill(Unit::Letters, count, layer.letters);
        if (arrives(Unit::Letters)) bringLetters(words, timesOf(text, clip), *arrival, local, layer.letters);
        if (way.letter != nullptr) moveLetters(words, timesOf(text, clip), way, local, layer.letters);
    }
}

// The text while it is being decoded: what is still other letters changes a few times a second.
std::string scrambled(std::string_view text, float part, Micros local) {
    constexpr std::string_view kOthers = "ABCDEFGHKLMNPRSTUVXYZ0123456789#%&$";
    constexpr int kTimesASecond = 15;
    const auto total = static_cast<float>(characterCount(text));
    const int tick = static_cast<int>(local * kTimesASecond / kSecond);
    std::string result;
    int number = 0;
    for (size_t at = 0; at < text.size(); number++) {
        const size_t next = nextCharacter(text, at);
        const bool isSpace = next - at == 1 && static_cast<unsigned char>(text[at]) <= ' ';
        if (isSpace || static_cast<float>(number) < (1 - part) * total) result += text.substr(at, next - at);
        else result += kOthers[static_cast<size_t>(Place{number}.chance(tick) * static_cast<float>(kOthers.size())) % kOthers.size()];
        at = next;
    }
    return result;
}

void refine(TextSource& source, float scale) {
    while (source.detail < kMostDetail && static_cast<float>(source.detail) < scale * 0.8f) source.detail *= 2;
}

TextSource textOf(const timeline::TextContent& text, const Clip& clip, Micros local, const Pose& pose, float scale, float maxWidth) {
    TextSource source;
    source.text = pose.scrambled > 0 ? scrambled(text.text, pose.scrambled, local) : text.text;
    source.style = text.style;
    source.karaoke = text.karaoke;
    source.maxWidth = maxWidth;
    if (text.karaoke != timeline::Karaoke::None) {
        const std::vector<timeline::TimedWord> times = timesOf(text, clip);
        source.spokenWord = spokenWord(times, local);
        if (source.spokenWord >= 0) {
            const timeline::TimedWord& word = times[static_cast<size_t>(source.spokenWord)];
            if (text.karaoke == timeline::Karaoke::Sweep || text.karaoke == timeline::Karaoke::Typing) source.spokenLetters = lettersSaid(word, local);
            if (isDrawn(text.karaoke) || (text.karaoke == timeline::Karaoke::Slide && source.spokenWord > 0)) source.step = stepOf(word, local);
        }
    }
    if (pose.letters < 1) source.characters = static_cast<size_t>(pose.letters * static_cast<float>(characterCount(text.text)));
    refine(source, scale);
    return source;
}

ModelSource modelOf(const Project& project, const timeline::ModelContent& model, Micros local) {
    ModelSource source{model.form, model.asset, std::nullopt, model.color, {kBodySize * model.width.at(local), kBodySize * model.height.at(local), kBodySize * model.depth.at(local)}, model.shine.at(local)};
    // A video on it begins again when it ends.
    if (const Asset* picture = project.asset(model.picture)) source.picture = MediaSource{picture->id, picture->duration > kLastFrame ? local % (picture->duration - kLastFrame) : 0};
    return source;
}

// `start`: where the clip lies among the marks of the project, also when it is inside of a group.
std::vector<EffectNow> effectsAt(const Project& project, const Clip& clip, Micros local, Micros start) {
    std::vector<EffectNow> now;
    for (const timeline::EffectUse& use : clip.look.effects) {
        if (!use.on || !use.covers(local) || findEffect(use.id) == nullptr) continue;
        const Micros end = use.to == 0 ? clip.duration : use.to;
        const timeline::Hit hit = timeline::hitAt(use.timing, project.markers, local, use.from, start);
        now.push_back({use.id, use.amount.at(local) * hit.strength, {use.dials[0].at(local), use.dials[1].at(local), use.dials[2].at(local)}, use.color,
                       static_cast<float>(toSeconds(local - use.from)), static_cast<float>(toSeconds(end - local)), hit.since, hit.count});
    }
    return now;
}

// `origin`: which time of the movie is the 0 of these tracks. Only inside of groups it is another.
FramePlan planTracks(const Project& project, const std::vector<Track>& tracks, Micros time, Micros origin = 0);
timeline::Carry carryIn(const Project& project, const std::vector<Track>& tracks, const Clip& clip, Micros time, int links);

// A layer may be pinned to what is seen in another one that is pinned itself. Those that end in a circle stop here.
constexpr int kMostLinks = 4;

// Of the cutouts of a file, the one that knows the moment, or almost: a transition goes over the ends of a clip.
const timeline::Cutout* cutoutAt(const Asset& asset, Micros time) {
    constexpr Micros kNear = kSecond;
    const timeline::Cutout* best = nullptr;
    Micros least = kNear;
    for (const timeline::Cutout& cutout : asset.cutouts) {
        const Micros away = std::max<Micros>({cutout.from - time, time - cutout.to, 0});
        if (away > least) continue;
        best = &cutout;
        least = away;
    }
    return best;
}

std::optional<MatteNow> matteOf(const Asset* asset, Micros time, const timeline::CutOut& cutOut) {
    const timeline::Cutout* found = asset == nullptr || !cutOut.on ? nullptr : cutoutAt(*asset, time);
    return found == nullptr ? std::nullopt : std::optional(MatteNow{found->path, cutOut});
}

struct Stood {
    Pose pose;        // of the whole clip
    float scale = 1;  // without what the pose does to it
};

// Puts the layer where the clip is at `inside`.
Stood stand(const Project& project, const std::vector<Track>& tracks, const Clip& clip, const std::vector<Coming>& comings, Micros inside, int links, Stance& layer) {
    const timeline::Transform& transform = clip.look.transform;
    Pose pose;
    poseUnit(clip, comings, inside, Unit::Whole, {}, pose);
    const timeline::Carry carry = carryIn(project, tracks, clip, clip.start + inside, links);
    const auto [x, y] = carry.carried(transform.x.at(inside), transform.y.at(inside));
    layer.x = x + pose.x;
    layer.y = y + pose.y;
    layer.scale = std::max(transform.scale.at(inside), 0.0f) * carry.scale * pose.scale;
    if (clip.as<timeline::ModelContent>() == nullptr) {
        layer.stretchX = std::max(transform.stretchX.at(inside), 0.0f);
        layer.stretchY = std::max(transform.stretchY.at(inside), 0.0f);
        layer.slant = timeline::Slant::ofDegrees(transform.slantX.at(inside), transform.slantY.at(inside));
    }
    layer.rotation = transform.rotation.at(inside) + carry.turn + pose.rotation;
    layer.opacity = carry.hidden ? 0 : std::clamp(transform.opacity.at(inside) * pose.opacity, 0.0f, 1.0f);
    layer.flipX = transform.flipX;
    layer.flipY = transform.flipY;
    layer.tiltX = transform.tiltX.at(inside) + pose.tiltX;
    layer.tiltY = transform.tiltY.at(inside) + pose.tiltY;
    layer.blur = std::clamp(transform.blur.at(inside) + pose.blur, 0.0f, 1.0f);
    layer.shown = pose.shown;
    if (const auto* text = clip.as<timeline::TextContent>()) moveUnits(*text, clip, comings, inside, layer);
    return {pose, transform.scale.at(inside) * carry.scale};
}

// `local` may lie a little outside of the clip in a transition. `tracks` are those the clip is on.
Layer layerOf(const Project& project, const std::vector<Track>& tracks, const Clip& clip, Micros local, bool isMain, int links = kMostLinks, Micros origin = 0) {
    const timeline::Look& look = clip.look;
    const Micros inside = std::clamp<Micros>(local, 0, clip.duration);
    const std::vector<Coming> comings = comingsOf(clip, inside);
    Layer layer;
    layer.clip = clip.id;
    const auto [pose, scale] = stand(project, tracks, clip, comings, inside, links, layer);
    layer.crop = look.crop;
    layer.adjust = at(look.adjust, inside);
    layer.grading = at(look.grading, inside);
    layer.filter = at(look.filter, inside);
    layer.effects = effectsAt(project, clip, inside, origin + clip.start);
    layer.mask = at(look.mask, inside);
    if (look.mask.shape == timeline::MaskShape::Free) layer.maskArea = maskAreaAt(look.mask.path, inside);
    if (look.mask.shape == timeline::MaskShape::Free && layer.maskArea.empty()) layer.mask.shape = timeline::MaskShape::None;
    layer.chroma = at(look.chroma, inside);
    if (clip.as<timeline::ModelContent>() == nullptr) layer.solid = at(look.solid, inside);
    layer.blend = look.blend;
    layer.seconds = static_cast<float>(toSeconds(inside));

    const float canvas = project.canvas.aspect();
    // Without a word for each kind of clip this does not compile, so a new one cannot be forgotten.
    std::visit(Overloaded{
        [&](const timeline::MediaContent& media) {
            const Asset* asset = project.asset(media.asset);
            const Micros last = asset == nullptr || asset->kind == AssetKind::Image ? 0 : std::max<Micros>(asset->duration - kLastFrame, 0);
            const bool isSlow = media.smooth && !media.frozen && asset != nullptr && asset->kind == AssetKind::Video && timeline::speedAt(media, local) < 1;
            const Micros time = std::clamp<Micros>(timeline::sourceTimeAt(media, local), 0, last);
            layer.source = MediaSource{media.asset, time, isSlow};
            const float seenWidth = 1 - look.crop.left - look.crop.right, seenHeight = 1 - look.crop.top - look.crop.bottom;
            const float width = asset == nullptr ? 1.0f : static_cast<float>(std::max(asset->width, 1)) * seenWidth;
            const float height = asset == nullptr ? 1.0f : static_cast<float>(std::max(asset->height, 1)) * seenHeight;
            fitInside(layer, width / height, canvas);
            if (asset != nullptr && asset->motion && media.steady > 0) {
                layer.aspect = static_cast<float>(std::max(asset->width, 1)) / static_cast<float>(std::max(asset->height, 1));
                layer.hold = steadyAt(*asset->motion, time, media.steady, layer.aspect);
            }
            if (isMain && project.canvas.fill) {
                const float larger = std::max(canvas / layer.width, 1 / layer.height);
                layer.width *= larger;
                layer.height *= larger;
            }
            layer.matte = matteOf(asset, time, at(look.cutOut, inside));
            if (isMain && !look.chroma.on && !layer.matte) layer.backdrop = project.canvas.blur;  // its blur would bring the wall back
        },
        [&](const timeline::TextContent& text) { layer.source = textOf(text, clip, inside, pose, scale * layer.stretched(), canvas * kTextRoom); },
        [&](const timeline::ShapeContent& content) {
            ShapeSource shape = shapeAt(content, inside);
            layer.width = shape.allWidth;
            layer.height = shape.allHeight;
            layer.source = std::move(shape);
        },
        [&](const timeline::BackdropContent& backdrop) {
            layer.source = patternAt(backdrop, inside);
            layer.height = 1;
            layer.width = canvas;
        },
        [&](const timeline::ModelContent& content) {
            const ModelSource model = modelOf(project, content, inside);
            layer.width = model.size[0];
            layer.height = model.size[1];
            layer.source = model;
        },
        [&](const timeline::GroupContent& group) {
            const Micros last = std::max<Micros>(timeline::durationOf(group.tracks) - 1, 0);
            layer.source = GroupSource{std::make_shared<const FramePlan>(planTracks(project, group.tracks, std::clamp<Micros>(group.start + local, 0, last), origin + clip.start - group.start))};
            layer.height = 1;
            layer.width = canvas;
        },
        [](const timeline::EffectContent&) {},  // these two are no layers
        [](const timeline::CameraContent&) {},
    }, clip.content);
    return layer;
}

// ---------------------------------------------------------------- pins

// The moment of the file the target was found in that a clip shows; nothing when it shows another file.
std::optional<Micros> momentShown(const Project& project, const Asset& found, const Clip& clip, Micros local) {
    const auto* media = clip.as<timeline::MediaContent>();
    const Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
    if (asset == nullptr) return std::nullopt;
    const Micros time = timeline::sourceTimeAt(*media, local);
    if (asset->id == found.id) return time;
    if (asset->reversedOf == found.id) return asset->reversedStart + asset->duration - time;
    return std::nullopt;
}

std::optional<Ground> groundIn(const Project& project, const std::vector<Track>& tracks, const Clip& video, bool isMain, Micros local, int links) {
    const auto* media = video.as<timeline::MediaContent>();
    const Asset* asset = media == nullptr ? nullptr : project.asset(media->asset);
    if (asset == nullptr || asset->kind == AssetKind::Audio) return std::nullopt;
    return groundOf(layerOf(project, tracks, video, local, isMain, links), static_cast<float>(std::max(asset->width, 1)) / static_cast<float>(std::max(asset->height, 1)));
}

std::optional<timeline::Spot> targetIn(const Project& project, const std::vector<Track>& tracks, timeline::TargetId id, timeline::ClipId wanted, Micros time, float calm, int links) {
    const Asset* found = project.assetOf(id);
    const timeline::Target* target = project.target(id);
    if (found == nullptr || !target->path) return std::nullopt;
    const Clip* best = nullptr;
    bool isMain = false;
    Micros bestAway = 0;
    for (const Track& track : tracks) {
        if (track.hidden || track.kind == TrackKind::Audio) continue;
        for (const Clip& clip : track.clips) {
            if (!momentShown(project, *found, clip, 0)) continue;
            const Micros away = std::max({clip.start - time, time - clip.end() + 1, Micros{0}});
            if (best != nullptr && (away > bestAway || (away == bestAway && clip.id != wanted))) continue;
            best = &clip;
            bestAway = away;
            isMain = track.kind == TrackKind::Main;
        }
    }
    if (best == nullptr) return std::nullopt;
    const Micros local = std::clamp<Micros>(time - best->start, 0, std::max<Micros>(best->duration - 1, 0));
    const std::optional<Ground> ground = groundIn(project, tracks, *best, isMain, local, links);
    if (!ground) return std::nullopt;
    timeline::Spot spot = ground->placed(spotAt(*target->path, *momentShown(project, *found, *best, local), calm));
    spot.seen &= bestAway == 0;
    return spot;
}

timeline::Carry carryIn(const Project& project, const std::vector<Track>& tracks, const Clip& clip, Micros time, int links) {
    if (!clip.pin || links <= 0) return {};
    const std::optional<timeline::Spot> now = targetIn(project, tracks, clip.pin.target, clip.pin.clip, time, clip.pin.calm, links - 1);
    return now ? timeline::carryOf(clip.pin, *now) : timeline::Carry{};
}

// The transition that is going on at `time`, if any. A clip off the main track may have lost the one it goes over into.
struct Change {
    const Clip *from = nullptr, *to = nullptr;
    Micros length = 0;
};

Change changeAt(const Track& track, Micros time) {
    if (!timeline::hasTransitions(track.kind)) return {};
    for (const Clip& clip : track.clips) {
        const Micros half = clip.transitionTime / 2;
        if (clip.transition.id.empty() || time < clip.end() - half || time >= clip.end() + half || findTransition(clip.transition.id) == nullptr) continue;
        const Clip* next = timeline::nextTo(track, clip);
        if (next == nullptr) continue;
        const Micros length = std::min({clip.transitionTime, clip.duration, next->duration});
        if (time >= clip.end() - length / 2 && time < clip.end() + length / 2) return {&clip, next, length};
    }
    return {};
}

// ---------------------------------------------------------------- depth

struct Space {
    View view;
    timeline::ClipId camera = timeline::ClipId::None;
    bool hasDepth = false;  // without it everything lies on the canvas, as it always did
};

Space spaceAt(const std::vector<Track>& tracks, Micros time) {
    Space space{viewAt({}, 0)};
    for (const Track& track : tracks) {
        const Clip* clip = track.hidden ? nullptr : timeline::clipAt(track, time);
        if (clip == nullptr) continue;
        if (const auto* camera = clip->as<timeline::CameraContent>()) {
            space = {viewAt(*camera, time - clip->start), clip->id, true};
        } else {
            space.hasDepth |= clip->as<timeline::ModelContent>() != nullptr || clip->look.transform.z.at(time - clip->start) != 0;
        }
    }
    return space;
}

// Puts a layer where the camera sees it. Captions, and what stays on the screen, are seen as without one.
void placeInSpace(const Clip& clip, Micros local, TrackKind kind, const Space& space, Stance& layer) {
    const bool isModel = clip.as<timeline::ModelContent>() != nullptr, stays = clip.look.transform.onScreen || kind == TrackKind::Caption;
    if (!space.hasDepth || (stays && !isModel)) return;
    const float z = clip.look.transform.z.at(std::clamp<Micros>(local, 0, clip.duration));
    layer.placement = placementOf(stays ? View{} : space.view, layer.x, layer.y, z, layer.rotation, layer.tiltX, layer.tiltY, !isModel);
    const float closeness = layer.placement->closeness;
    if (!stays && closeness > 0) layer.blur = std::min(layer.blur + space.view.soften * std::fabs(layer.placement->middle()[2] - space.view.focus) / kEye, 1.0f);
}

// About as large as it gets when it is drawn.
void measureText(const TextSource& text, float& width, float& height) {
    constexpr float kLetter = 0.55f;  // of the height of a line
    const float all = static_cast<float>(characterCount(text.text)) * kLetter * text.style.size;
    width = std::min(all, text.maxWidth);
    height = std::ceil(all / std::max(text.maxWidth, 0.01f)) * text.style.size * text.style.lineSpacing;
}

// ---------------------------------------------------------------- movement that is smeared

constexpr Micros kLongestShutter = kSecond / 15;  // it is open so long at most: twice as long as a picture of most videos is shown
constexpr float kStill = 0.002f, kSmearStep = 0.005f;  // canvas heights: what nobody sees move, and how far one picture may be from the next
constexpr int kFewestSteps = 3, kMostSteps = 28, kMostBodySteps = 12;  // a body is drawn anew for each

float wayBetween(const Pose& a, const Pose& b, float size) {
    const float turned = (std::fabs(b.rotation - a.rotation) + std::fabs(b.tiltX - a.tiltX) + std::fabs(b.tiltY - a.tiltY)) * std::numbers::pi_v<float> / 180;
    const float grown = std::fabs(b.scale - a.scale) + std::fabs(b.stretchX - a.stretchX) + std::fabs(b.stretchY - a.stretchY) + std::fabs(b.lean - a.lean);
    return size * (std::hypot(b.x - a.x, b.y - a.y) + std::hypot(b.slipX - a.slipX, b.slipY - a.slipY) + (turned + grown) / 2);
}

// About how far the part of a layer goes that goes farthest.
float wayBetween(const Stance& a, const Stance& b, float width, float height, float textSize) {
    const auto cornersOf = [&](const Stance& s) {
        const float closeness = s.placement ? std::max(s.placement->closeness, 0.0f) : 1, scale = s.scale * closeness;
        return Outline{timeline::ClipId::None, s.placement ? s.placement->x : s.x, s.placement ? s.placement->y : s.y, width * scale * s.stretchX, height * scale * s.stretchY,
                       s.placement ? s.placement->rotation() : s.rotation, closeness, s.slant}.corners();
    };
    const auto from = cornersOf(a), to = cornersOf(b);
    float way = 0;
    for (size_t i = 0; i < from.size(); i++) way = std::max(way, std::hypot(to[i].x - from[i].x, to[i].y - from[i].y));
    way += (std::fabs(b.tiltX - a.tiltX) * height + std::fabs(b.tiltY - a.tiltY) * width) * b.scale / 2 * std::numbers::pi_v<float> / 180;
    float ofPieces = 0;
    for (size_t i = 0; i < std::min(a.words.size(), b.words.size()); i++) ofPieces = std::max(ofPieces, wayBetween(a.words[i], b.words[i], textSize * b.scale));
    for (size_t i = 0; i < std::min(a.letters.size(), b.letters.size()); i++) ofPieces = std::max(ofPieces, wayBetween(a.letters[i], b.letters[i], textSize * b.scale));
    return way + ofPieces;
}

// Where the clip is while the shutter is open around `local`, the camera moving too. Nothing for one that stands still.
std::vector<Stance> smearOf(const Project& project, const std::vector<Track>& tracks, const Clip& clip, Micros local, TrackKind kind, const Layer& now) {
    const auto open = static_cast<Micros>(std::clamp(clip.look.motion.blur, 0.0f, 1.0f) * static_cast<float>(kLongestShutter));
    if (open <= 0) return {};
    const auto stanceAt = [&](Micros at) {
        const Micros inside = std::clamp<Micros>(at, 0, clip.duration);
        Stance stance;
        stand(project, tracks, clip, comingsOf(clip, inside), inside, kMostLinks, stance);
        placeInSpace(clip, inside, kind, spaceAt(tracks, clip.start + at), stance);
        return stance;
    };
    float width = now.width, height = now.height, textSize = 0;
    if (const auto* text = std::get_if<TextSource>(&now.source)) {
        measureText(*text, width, height);
        textSize = text->style.size;
    }
    const float way = wayBetween(stanceAt(local - open / 2), now, width, height, textSize) + wayBetween(now, stanceAt(local + open / 2), width, height, textSize);
    if (way < kStill) return {};
    const int most = std::holds_alternative<ModelSource>(now.source) ? kMostBodySteps : kMostSteps;
    const int count = static_cast<int>(std::clamp(std::ceil(way / kSmearStep), static_cast<float>(kFewestSteps), static_cast<float>(most)));
    std::vector<Stance> smear;
    for (int i = 0; i < count; i++) smear.push_back(stanceAt(local - open / 2 + open * (2 * i + 1) / (2 * count)));
    return smear;
}

// A layer as it is seen in the movie.
Layer seenLayer(const Project& project, const std::vector<Track>& tracks, const Clip& clip, Micros local, TrackKind kind, const Space& space, Micros origin) {
    Layer layer = layerOf(project, tracks, clip, local, kind == TrackKind::Main, kMostLinks, origin);
    placeInSpace(clip, local, kind, space, layer);
    auto* text = std::get_if<TextSource>(&layer.source);
    if (text != nullptr && layer.placement) refine(*text, layer.scale * layer.stretched() * std::min(layer.placement->closeness, kMostCloseness));
    layer.smear = smearOf(project, tracks, clip, local, kind, layer);
    return layer;
}

// From far to near, among those that follow each other: an effect in between changes only what is under it. What stays on
// the screen stays in its place too.
void sortByDepth(std::vector<Step>& steps) {
    const auto placementOf = [](const Step& step) {
        const auto* draw = std::get_if<DrawLayer>(&step);
        return draw != nullptr && draw->layer.placement ? &*draw->layer.placement : nullptr;
    };
    auto first = steps.begin();
    for (auto step = steps.begin(); step != steps.end(); ++step) {
        const Placement* placement = placementOf(*step);
        if (placement == nullptr) {
            first = step + 1;
            continue;
        }
        const auto before = std::find_if(first, step, [&](const Step& other) { return liesBehind(*placement, *placementOf(other)); });
        std::rotate(before, step, step + 1);
    }
}

// What the track shows, alone or on its way to the next clip.
void planPictures(const Project& project, const std::vector<Track>& tracks, const Track& track, Micros time, const Space& space, Micros origin, FramePlan& plan) {
    const auto seen = [&](const Clip& clip) { return seenLayer(project, tracks, clip, time - clip.start, track.kind, space, origin); };
    if (const Change change = changeAt(track, time); change.from != nullptr) {
        const float progress = part(time - (change.from->end() - change.length / 2), change.length);
        plan.steps.push_back(DrawTransition{seen(*change.from), seen(*change.to), change.from->transition.id, progress, track.kind != TrackKind::Main});
    } else if (const Clip* clip = timeline::clipAt(track, time)) {
        plan.steps.push_back(DrawLayer{seen(*clip)});
    }
}

ApplyEffect effectOf(const Project& project, const Clip& clip, Micros local, Micros origin) {
    return {effectsAt(project, clip, local, origin + clip.start), at(clip.look.filter, local), at(clip.look.adjust, local), at(clip.look.grading, local), clip.look.transform.opacity.at(local), static_cast<float>(toSeconds(local))};
}

FramePlan planTracks(const Project& project, const std::vector<Track>& tracks, Micros time, Micros origin) {
    FramePlan plan;
    plan.background = project.canvas.background;
    const Space space = spaceAt(tracks, time);
    plan.view = space.view;
    for (const Track& track : tracks) {
        if (track.hidden || track.kind == TrackKind::Audio) continue;
        if (track.kind != TrackKind::Effect) {
            planPictures(project, tracks, track, time, space, origin, plan);
        } else if (const Clip* clip = timeline::clipAt(track, time); clip != nullptr && clip->as<timeline::CameraContent>() == nullptr) {
            plan.steps.push_back(effectOf(project, *clip, time - clip->start, origin));
        }
    }
    plan.isScene = !tracks.front().hidden && !plan.steps.empty() && timeline::clipAt(tracks.front(), time) != nullptr;
    if (space.hasDepth) sortByDepth(plan.steps);
    return plan;
}

// Every layer of a plan, and those inside of groups.
void forEachLayer(const FramePlan& plan, const std::function<void(const Layer&)>& visit) {
    const auto see = [&visit](const Layer& layer) {
        visit(layer);
        if (const auto* group = std::get_if<GroupSource>(&layer.source)) forEachLayer(*group->plan, visit);
    };
    for (const Step& step : plan.steps) {
        if (const auto* draw = std::get_if<DrawLayer>(&step)) see(draw->layer);
        if (const auto* transition = std::get_if<DrawTransition>(&step)) {
            see(transition->from);
            see(transition->to);
        }
    }
}

}  // namespace

FramePlan planFrame(const Project& project, Micros time) { return planTracks(project, project.tracks, time); }

std::optional<Ground> groundAt(const Project& project, const Clip& video, Micros time) {
    const Track* track = project.trackOf(video.id);
    return groundIn(project, project.tracks, video, track != nullptr && track->kind == TrackKind::Main, std::clamp<Micros>(time - video.start, 0, video.duration), kMostLinks);
}

std::optional<timeline::Spot> targetAt(const Project& project, timeline::TargetId target, timeline::ClipId clip, Micros time, float calm) {
    return targetIn(project, project.tracks, target, clip, time, calm, kMostLinks);
}

timeline::Carry carryAt(const Project& project, const Clip& clip, Micros time) { return carryIn(project, project.tracks, clip, time, kMostLinks); }

Scene sceneAt(const Project& project, Micros time) {
    const Space space = spaceAt(project.tracks, time);
    Scene scene{space.view, space.camera, {}};
    View outside;
    outside.matrix = {};
    for (const Track& track : project.tracks) {
        if (track.hidden || track.kind == TrackKind::Audio || track.kind == TrackKind::Effect || track.kind == TrackKind::Caption) continue;
        const Clip* clip = timeline::clipAt(track, time);
        if (clip == nullptr || clip->look.transform.onScreen) continue;
        const Micros local = time - clip->start;
        const Layer layer = layerOf(project, project.tracks, *clip, local, track.kind == TrackKind::Main);
        const auto* model = std::get_if<ModelSource>(&layer.source);
        Stand stand{clip->id, placementOf(outside, layer.x, layer.y, clip->look.transform.z.at(local), layer.rotation, layer.tiltX, layer.tiltY, model == nullptr).body, layer.width, layer.height, model == nullptr ? layer.solid.depth : model->size[2]};
        if (const auto* text = std::get_if<TextSource>(&layer.source)) measureText(*text, stand.width, stand.height);
        stand.width *= layer.scale * layer.stretchX;
        stand.height *= layer.scale * layer.stretchY;
        stand.thickness *= layer.scale;
        scene.stands.push_back(stand);
    }
    return scene;
}

std::vector<NeededFrame> neededFrames(const FramePlan& plan) {
    std::vector<NeededFrame> needed;
    forEachLayer(plan, [&needed](const Layer& layer) {
        if (const auto* media = std::get_if<MediaSource>(&layer.source)) needed.push_back({layer.clip, *media});
        if (const auto* model = std::get_if<ModelSource>(&layer.source); model != nullptr && model->picture) needed.push_back({layer.clip, *model->picture});
    });
    return needed;
}

std::vector<timeline::AssetId> neededModels(const FramePlan& plan) {
    std::vector<timeline::AssetId> needed;
    forEachLayer(plan, [&needed](const Layer& layer) {
        if (const auto* model = std::get_if<ModelSource>(&layer.source); model != nullptr && model->form.empty()) needed.push_back(model->asset);
    });
    return needed;
}

std::vector<timeline::AssetId> neededLuts(const FramePlan& plan) {
    std::vector<timeline::AssetId> needed;
    const auto need = [&needed](const timeline::Grading& grading) {
        if (grading.lut != timeline::AssetId::None) needed.push_back(grading.lut);
    };
    const auto look = [&need](const FramePlan& in) {
        for (const Step& step : in.steps) {
            if (const auto* effect = std::get_if<ApplyEffect>(&step)) need(effect->grading);
        }
    };
    look(plan);
    forEachLayer(plan, [&](const Layer& layer) {
        need(layer.grading);
        if (const auto* group = std::get_if<GroupSource>(&layer.source)) look(*group->plan);
    });
    return needed;
}

std::optional<FramePlan> planWithRoom(const FramePlan& plan, float canvasAspect, float times) {
    constexpr float kSlack = 0.002f;
    if (plan.isScene) return std::nullopt;
    bool sticksOut = false;
    FramePlan small = plan;
    for (Step& step : small.steps) {
        // Effects and depth are measured by the canvas, so they would not stay as they are.
        auto* draw = std::get_if<DrawLayer>(&step);
        if (draw == nullptr || draw->layer.placement || !draw->layer.effects.empty() || draw->layer.backdrop > 0) return std::nullopt;
        Layer& layer = draw->layer;
        float width = layer.width, height = layer.height;
        if (const auto* text = std::get_if<TextSource>(&layer.source)) {
            width = text->maxWidth;
            height = 2 * text->style.size;
        }
        const auto [halfWidth, halfHeight] = timeline::reachOf(width * layer.scale * layer.stretchX, height * layer.scale * layer.stretchY, layer.slant, layer.rotation);
        sticksOut |= std::fabs(layer.x) + halfWidth > canvasAspect / 2 + kSlack || std::fabs(layer.y) + halfHeight > 0.5f + kSlack;
        const auto shrink = [times](Stance& stance) {
            stance.x /= times;
            stance.y /= times;
            stance.scale /= times;
            stance.blur /= times;
        };
        shrink(layer);
        std::for_each(layer.smear.begin(), layer.smear.end(), shrink);
    }
    return sticksOut ? std::optional(std::move(small)) : std::nullopt;
}

FramePlan inspected(FramePlan plan, const Inspection& inspection) {
    if (inspection.kind == Inspection::Kind::None) return plan;
    std::optional<Layer> found;
    const auto look = [&](Layer& layer) {
        if (layer.clip == inspection.clip) found = std::move(layer);
    };
    for (Step& step : plan.steps) {
        if (auto* draw = std::get_if<DrawLayer>(&step)) look(draw->layer);
        if (auto* transition = std::get_if<DrawTransition>(&step)) {
            look(transition->from);
            look(transition->to);
        }
        if (found) break;
    }
    if (!found) return plan;
    found->adjust = {};
    found->grading = {};
    found->filter = {};
    found->mask = {};
    found->solid = {};
    found->effects.clear();
    found->smear.clear();
    found->opacity = found->shown = 1;
    found->blur = found->backdrop = 0;
    found->blend = timeline::Blend::Normal;
    found->showsMatte = inspection.kind == Inspection::Kind::Matte;
    if (!found->showsMatte) {
        found->chroma = {};
        found->matte.reset();
    }
    plan.steps.clear();
    plan.steps.push_back(DrawLayer{std::move(*found)});
    plan.background = {};
    return plan;
}

bool hasBodies(const FramePlan& plan) {
    bool any = false;
    forEachLayer(plan, [&any](const Layer& layer) { any |= std::holds_alternative<ModelSource>(layer.source); });
    return any;
}

}  // namespace kortavo::render
