#include "gl/compositor.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "gl/hardware_texture.h"
#include "gl/shape_bands.h"
#include "gl/shaders.h"
#include "model/forms.h"

namespace kortavo::gl {
namespace {

using render::Layer;
using timeline::Blend;

constexpr float kRadians = std::numbers::pi_v<float> / 180;
constexpr float kFaceStep = 64;     // pixels: the sides of the flat picture of a thick layer are a multiple of it
constexpr int kMostFaceSteps = 40;
constexpr float kZoomRoom = 1.5f;    // frames are kept this much larger than the canvas, for zooming in
constexpr float kBlurReach = 0.08f;  // of the strongest blur, in canvas heights
constexpr float kKeyEdge = 0.015f;   // how far the edge of a green screen can be moved, in heights of the picture
constexpr int kBackdropShare = 8;    // the blurred backdrop is drawn this much smaller
constexpr size_t kFramesInFlight = 3;
constexpr int kLargestPicture = 2048;  // of a shape
constexpr int kLargestText = 4096;     // whose letters move
constexpr float kPieceRoom = 1.6f;    // around a text, in its size, for letters that fly
constexpr int kMaskSide = 640;         // the longer side of what is known about a free mask
constexpr size_t kMostCoarse = 8;      // pictures that eight bits can add up before one sees it
constexpr size_t kMostPrograms = 32;   // of effects, transitions and patterns
constexpr int kToneSteps = 256;        // of a curve, and around the wheel of hues; as in layerShader()
constexpr int kTonesSlot = 1, kLutSlot = 2, kMaskSlot = 3, kCutSlot = 4;  // of textures, beside the picture

float unit(uint8_t value) { return static_cast<float>(value) / 255.0f; }

// Colors in textures are multiplied by their alpha, so one function per blend does it.
void setBlend(Blend blend) {
    glEnable(GL_BLEND);
    glBlendEquationSeparate(blend == Blend::Lighten ? GL_MAX : blend == Blend::Darken ? GL_MIN : GL_FUNC_ADD, GL_FUNC_ADD);
    switch (blend) {
        case Blend::Add: glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
        case Blend::Screen: glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
        case Blend::Multiply: glBlendFuncSeparate(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
        default: glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
    }
}

// GL_MIN knows no transparency: where a layer has nothing, it must be white to change nothing.
float groundOf(Blend blend) { return blend == Blend::Darken ? 1 : 0; }

// Of a layer or an effect: whether its colors stay as they are.
template <typename What>
bool isPlain(const What& what) { return what.adjust == timeline::Adjustments{} && what.filter.id.empty() && what.grading == timeline::Grading{}; }

// The look of a layer that is on a picture of the whole canvas already.
Layer asCanvas(const Layer& layer) {
    Layer all = layer;
    all.placement.reset();
    all.x = all.y = all.rotation = all.tiltX = all.tiltY = 0;
    all.scale = 1;
    all.flipX = all.flipY = false;
    all.crop = {};
    all.mask = {};
    all.maskArea.clear();
    all.solid = {};
    all.chroma = {};
    return all;
}

void setKey(const Program& p, const timeline::ChromaKey& key) {
    static constexpr const char* kKeys[] = {"keys[0]", "keys[1]", "keys[2]", "keys[3]"};
    static_assert(std::size(kKeys) == timeline::kMostKeyColors);
    const size_t count = key.on ? std::min(key.more.size() + 1, timeline::kMostKeyColors) : 0;
    p.setInt("keyCount", static_cast<int>(count));
    if (count == 0) return;
    for (size_t i = 0; i < count; i++) {
        const Color color = i == 0 ? key.color : key.more[i - 1];
        p.set(kKeys[i], unit(color.r), unit(color.g), unit(color.b));
    }
    p.set("keyMatch", key.method == timeline::KeyMethod::Exact ? 1 : 0, key.reach, key.softness, key.light);
    p.set("keyMatte", key.black, key.white, key.shrink * kKeyEdge, std::max(key.feather, 0.0f) * kKeyEdge).set("keySpill", key.spill, key.keep);
}

void setCutOut(const Program& p, GLuint matte, int width, int height, const std::optional<render::MatteNow>& now) {
    p.set("isCutOut", matte != 0 ? 1 : 0);
    // A sampler must have a texture even when nothing reads it, and the slot of another one will not do.
    p.setTexture("cut", kCutSlot, matte);
    if (matte == 0) return;
    p.set("cutSize", static_cast<float>(width), static_cast<float>(height)).set("cutInverted", now->edge.inverted ? 1 : 0);
    p.set("cutEdge", now->edge.shrink * kKeyEdge, std::max(now->edge.feather, 0.0f) * kKeyEdge);
}

// The body of a layer that needs nothing done to its picture, so that others can be in the same one.
const Layer* plainBody(const render::Step& step) {
    const auto* draw = std::get_if<render::DrawLayer>(&step);
    if (draw == nullptr) return nullptr;
    const Layer& layer = draw->layer;
    const bool isPlainBody = std::holds_alternative<render::ModelSource>(layer.source) && layer.placement && layer.placement->closeness > 0 && layer.effects.empty() && layer.opacity >= 1 && layer.blur <= 0 &&
                             layer.shown >= 1 && layer.smear.empty() && layer.blend == Blend::Normal && isPlain(layer);
    return isPlainBody ? &layer : nullptr;
}

// How much finer a shape is drawn when the camera comes near. In steps, or it would be drawn again with every frame.
float finer(const Layer& layer) {
    const float closeness = layer.placement ? layer.placement->closeness : 1;
    return closeness <= 1 ? 1.0f : closeness <= 2 ? 2.0f : 4.0f;
}

constexpr float kUsualShine = 0.4f;  // a file then shines as it says itself
constexpr float kSolid = 0.98f;       // what is less see-through than this hides what is behind it

struct Box {
    int left, top, right, bottom;

    int width() const { return right - left; }
    int height() const { return bottom - top; }
};

// Where the layers are, in pixels, and as much of what is around them as they may melt into. Nothing when none is seen.
std::optional<Box> boxAround(std::span<const render::Outline> outlines, float around, int width, int height) {
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    float left = 1, top = 1, right = 0, bottom = 0;
    for (const render::Outline& outline : outlines) {
        for (const timeline::Point corner : outline.corners()) {
            left = std::min(left, (corner.x - around) / aspect + 0.5f);
            right = std::max(right, (corner.x + around) / aspect + 0.5f);
            top = std::min(top, corner.y - around + 0.5f);
            bottom = std::max(bottom, corner.y + around + 0.5f);
        }
    }
    const auto pixels = [](float part, int all) { return std::clamp(static_cast<int>(std::lround(part * static_cast<float>(all))), 0, all); };
    const Box box{pixels(left, width), pixels(top, height), pixels(right, width), pixels(bottom, height)};
    return box.width() < 1 || box.height() < 1 ? std::nullopt : std::optional(box);
}

// Whether something of it may lie outside of its outline.
bool reachesOut(const Layer& layer) { return !std::holds_alternative<render::MediaSource>(layer.source) || !layer.effects.empty() || layer.blur > 0 || !layer.smear.empty(); }

int even(float value) { return std::max(2, static_cast<int>(std::lround(value / 2)) * 2); }

}  // namespace

Compositor::Compositor(render::TextPainter& text)
    : text_(text), layer_(kQuadVertex, layerShader()), solid_(kCanvasVertex, solidShader()), copy_(kCanvasVertex, copyShader()), matte_(kCanvasVertex, matteShader()), blur_(kCanvasVertex, blurShader()),
      import_(kCanvasVertex, importShader(false)),
#ifdef __ANDROID__
      importExternal_(kCanvasVertex, importShader(true)),
#else
      importExternal_(kCanvasVertex, importShader(false)),
#endif
      piece_(kQuadVertex, pieceShader()), shape_(kCanvasVertex, shapeShader()), mask_(kCanvasVertex, maskShader()), body_(kBodyVertex, bodyShader()), surface_(kBodyVertex, surfaceShader()) {
    glGenVertexArrays(1, &vertices_);
}

Compositor::~Compositor() { glDeleteVertexArrays(1, &vertices_); }

void Compositor::paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) {
    if (width != width_ || height != height_) {
        kept_.clear();
        keptShapes_.clear();
        keptMasks_.clear();
        between_.clear();
        pool_.clear();
        room_.reset();
        width_ = width;
        height_ = height;
    }
    painting_++;
    frames_ = &frames;
    background_ = plan.background;
    view_ = plan.view;
    outlines_.clear();
    for (auto& [key, kept] : kept_) kept.used = false;
    for (auto& [key, kept] : keptShapes_) kept.used = false;
    for (auto& [key, kept] : keptMasks_) kept.used = false;
    for (auto& [key, kept] : keptBodies_) kept.used = false;
    for (KeptTones& kept : tones_) kept.used = false;
    for (KeptLut& kept : luts_) kept.used = false;
    between_.begin();
    reading_.emplace_back();
    if (reading_.size() > kFramesInFlight) reading_.pop_front();

    glBindVertexArray(vertices_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    canvas_ = pool_.take(width, height);
    clearToGround(*canvas_);
    carryOutAll(plan.steps);

    std::erase_if(kept_, [](const auto& entry) { return !entry.second.used; });
    std::erase_if(keptShapes_, [](const auto& entry) { return !entry.second.used; });
    std::erase_if(keptMasks_, [](const auto& entry) { return !entry.second.used; });
    std::erase_if(keptBodies_, [](const auto& entry) { return !entry.second.used; });
    std::erase_if(tones_, [](const KeptTones& kept) { return !kept.used; });
    std::erase_if(luts_, [](const KeptLut& kept) { return !kept.used; });
    between_.end();
    forgetOldPrograms();
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Compositor::copyTo(unsigned framebuffer, int width, int height) {
    if (!canvas_) return;
    glBindVertexArray(vertices_);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    copy_.use().setTexture("picture", 0, canvas_->texture()).set("opacity", 1).set("ground", 0).set("upsideDown", 1).draw();
}

Pixels Compositor::copy(int width, int height) {
    if (!canvas_) return {};
    Target small(width, height);
    copyTo(small.framebuffer(), width, height);
    Pixels pixels = Pixels::blank(width, height);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.rgba.data());
    // OpenGL gives the lowest row first.
    for (int y = 0; y < height / 2; y++) std::swap_ranges(pixels.at(0, y), pixels.at(0, y) + width * 4, pixels.at(0, height - 1 - y));
    return pixels;
}

// ---------------------------------------------------------------- steps

void Compositor::carryOutAll(const std::vector<render::Step>& steps) {
    for (size_t i = 0; i < steps.size();) {
        if (const size_t next = carryOutBodies(steps, i); next > i) {
            i = next;
            continue;
        }
        std::visit([this](const auto& what) { carryOut(what); }, steps[i++]);
    }
}

void Compositor::clearToGround(Target& target) const {
    const float whole = unit(background_.a);
    target.clear(unit(background_.r) * whole, unit(background_.g) * whole, unit(background_.b) * whole, whole);
}

void Compositor::carryOut(const render::DrawTransition& step) {
    if (step.isOver) return carryOutOver(step);
    const auto before = pool_.take(width_, height_), after = pool_.take(width_, height_);
    const std::pair<const Layer*, Target*> sides[] = {{&step.from, before.get()}, {&step.to, after.get()}};
    for (const auto& [layer, target] : sides) {
        clearToGround(*target);
        drawLayer(*layer, *target);
    }
    drawTransition(step, before->texture(), after->texture(), *canvas_);
}

void Compositor::drawTransition(const render::DrawTransition& step, GLuint before, GLuint after, Target& target) {
    target.bind();
    glDisable(GL_BLEND);
    const Program& program = programOf("transition", *render::findTransition(step.id), transitionShader);
    setTools(program.use(), 0, target);
    program.setTexture("before", 0, before).setTexture("after", 1, after).set("progress", step.progress).draw();
}

// Transitions are written for pictures that hide everything. So this one happens within the place of the two layers, once on
// black and once on white: what differs is see-through.
void Compositor::carryOutOver(const render::DrawTransition& step) {
    const auto before = pool_.take(width_, height_), after = pool_.take(width_, height_);
    const std::pair<const Layer*, Target*> sides[] = {{&step.from, before.get()}, {&step.to, after.get()}};
    const size_t known = outlines_.size();
    for (const auto& [layer, target] : sides) {
        target->clear(0, 0, 0, 0);
        Layer alone = *layer;
        alone.blend = Blend::Normal;
        drawLayer(alone, *target);
    }
    constexpr float kAround = 0.05f, kAroundSmear = 0.2f;  // canvas heights, for glows and shadows, and for what goes far in a moment
    const float around = !step.from.smear.empty() || !step.to.smear.empty() || step.from.solid.depth > 0 || step.to.solid.depth > 0 ? kAroundSmear : reachesOut(step.from) || reachesOut(step.to) ? kAround : 0;
    const auto box = boxAround(std::span(outlines_).subspan(known), around, width_, height_);
    if (!box) return;
    TargetPool::Lent grounds[2];
    for (int white = 0; white < 2; white++) {
        const TargetPool::Lent parts[] = {pool_.take(box->width(), box->height()), pool_.take(box->width(), box->height())};
        for (size_t i = 0; i < 2; i++) {
            const auto ground = static_cast<float>(white);
            parts[i]->clear(ground, ground, ground, 1);
            glViewport(-box->left, -box->top, width_, height_);
            drawCopy(sides[i].second->texture(), 1, Blend::Normal);
        }
        grounds[white] = pool_.take(box->width(), box->height());
        drawTransition(step, parts[0]->texture(), parts[1]->texture(), *grounds[white]);
    }
    const auto whole = pool_.take(width_, height_);
    whole->clear(0, 0, 0, 0);
    glViewport(box->left, box->top, box->width(), box->height());
    glDisable(GL_BLEND);
    matte_.use().setTexture("onBlack", 0, grounds[0]->texture()).setTexture("onWhite", 1, grounds[1]->texture()).set("upsideDown", 0).draw();
    canvas_->bind();
    drawCopy(whole->texture(), 1, step.progress < 0.5f ? step.from.blend : step.to.blend);
}

void Compositor::carryOut(const render::ApplyEffect& step) {
    if (!isPlain(step)) {
        Layer all;
        all.x = all.y = 0;
        all.adjust = step.adjust;
        all.filter = step.filter;
        all.grading = step.grading;
        all.seconds = step.seconds;
        const auto copy = pool_.take(width_, height_);
        copy->clear(0, 0, 0, 0);
        drawCopy(canvas_->texture(), 1, Blend::Normal);
        if (step.opacity >= 1) clearToGround(*canvas_);  // what is see-through would lie over itself
        drawPicture(all, {copy->texture(), aspect(), 1, nullptr, 0, 0}, step.opacity, *canvas_, Blend::Normal);
    }
    if (step.effects.empty()) return;
    auto before = pool_.take(width_, height_);
    before->clear(0, 0, 0, 0);
    drawCopy(canvas_->texture(), 1, Blend::Normal);
    const auto changed = withEffects(step.effects, std::move(before), {});
    // Where an effect leaves nothing, the background is seen, not what was there before.
    const auto whole = pool_.take(width_, height_);
    clearToGround(*whole);
    drawCopy(changed->texture(), 1, Blend::Normal);
    if (step.opacity >= 1) clearToGround(*canvas_);
    canvas_->bind();
    drawCopy(whole->texture(), step.opacity, Blend::Normal);
}

void Compositor::drawLayer(const Layer& given, Target& target) {
    if (given.placement && given.placement->closeness <= 0) return;  // behind the camera
    const std::optional<Picture> picture = pictureOf(given);
    if (!picture) return;
    const float width = picture->seenWidth > 0 ? picture->seenWidth : picture->width, height = picture->seenHeight > 0 ? picture->seenHeight : picture->height;
    render::Outline outline{given.clip, given.x, given.y, width * given.scale * given.stretchX, height * given.scale * given.stretchY, given.rotation, 1, given.slant};
    if (const auto& placement = given.placement) outline = {given.clip, placement->x, placement->y, outline.width * placement->closeness, outline.height * placement->closeness, placement->rotation(), placement->closeness, given.slant};
    outlines_.push_back(outline);
    // A body was drawn where it is already, on a picture as large as the canvas.
    const bool isBody = std::holds_alternative<render::ModelSource>(given.source);
    const Layer layer = isBody ? asCanvas(given) : given;
    if (layer.backdrop > 0) drawBackdrop(layer, *picture, target);
    const bool isSmeared = !layer.smear.empty();
    if (layer.effects.empty() && !isSmeared) {
        drawPicture(layer, *picture, layer.opacity, target, layer.blend);
        return;
    }
    // The effect sees the layer alone on an empty canvas, so it can reach over its edges.
    TargetPool::Lent alone;
    if (isSmeared) {
        alone = drawSmear(given, *picture);
    } else {
        alone = pool_.take(width_, height_);
        alone->clear(0, 0, 0, 0);
        drawPicture(layer, *picture, layer.opacity, *alone, Blend::Normal);
    }
    const auto changed = withEffects(layer.effects, std::move(alone), {outline.x / aspect() + 0.5f, outline.y + 0.5f, outline.width / aspect() / 2, outline.height / 2});
    target.bind();
    drawCopy(changed->texture(), 1, layer.blend);
}

TargetPool::Lent Compositor::drawSmear(const Layer& layer, const Picture& picture) {
    auto sum = pool_.take(width_, height_, addsUp_ ? GL_RGBA16F : GL_RGBA8);
    sum->clear(0, 0, 0, 0);
    const size_t count = addsUp_ ? layer.smear.size() : std::min(layer.smear.size(), kMostCoarse);
    const bool isBody = std::holds_alternative<render::ModelSource>(layer.source);
    const auto movesPieces = [](const render::Stance& stance) { return !stance.words.empty() || !stance.letters.empty(); };
    // Else the picture itself is always the same, and only its place is another.
    const bool isOther = isBody || std::any_of(layer.smear.begin(), layer.smear.end(), movesPieces) || movesPieces(layer);
    Layer moment = layer;
    for (size_t i = 0; i < count; i++) {
        static_cast<render::Stance&>(moment) = layer.smear[(2 * i + 1) * layer.smear.size() / (2 * count)];
        if (moment.placement && moment.placement->closeness <= 0) continue;
        const std::optional<Picture> other = isOther ? pictureOf(moment) : std::nullopt;
        if (isOther && !other) continue;
        drawPicture(isBody ? asCanvas(moment) : moment, other ? *other : picture, moment.opacity / static_cast<float>(count), *sum, Blend::Normal, Mix::AddUp);
    }
    return sum;
}

// Drawn anew only when the points or the place of the mask change.
GLuint Compositor::maskField(const Layer& layer, float shape) {
    KeptMask& kept = keptMasks_[layer.clip];
    kept.used = true;
    timeline::Mask mask = layer.mask;
    mask.feather = 0;  // these come later
    mask.inverted = false;
    if (kept.target && kept.shape == shape && kept.mask == mask && kept.area == layer.maskArea) return kept.target->texture();
    std::vector<float> numbers;
    for (size_t i = 0, first = 0; i < layer.maskArea.size(); i++) {
        if (layer.maskArea[i].begins) first = i;
        const auto &here = layer.maskArea[i], &next = i + 1 < layer.maskArea.size() && !layer.maskArea[i + 1].begins ? layer.maskArea[i + 1] : layer.maskArea[first];
        numbers.insert(numbers.end(), {here.x, here.y, next.x, next.y});
    }
    const Texture edges(numbers);
    const auto side = [](float part) { return std::max(even(static_cast<float>(kMaskSide) * std::min(part, 1.0f)), 16); };
    kept.target = pool_.take(side(shape), side(1 / shape));
    kept.target->bind();
    glDisable(GL_BLEND);
    mask_.use().set("upsideDown", 0).setTexture("edges", 0, edges.id()).setInt("areaFrom", 0).setInt("areaCount", static_cast<int>(layer.maskArea.size()));
    mask_.set("maskPlace", mask.x, mask.y, mask.size, mask.rotation * kRadians).set("shape", shape).draw();
    kept.area = layer.maskArea;
    kept.mask = mask;
    kept.shape = shape;
    return kept.target->texture();
}

void Compositor::drawPicture(const Layer& layer, const Picture& picture, float opacity, Target& target, Blend blend, Mix mix) {
    if (timeline::isFlat(layer.solid)) drawFlat(layer, picture, opacity, target, blend, mix, nullptr);
    else drawSolid(layer, picture, opacity, target, blend, mix);
}

void Compositor::drawSolid(const Layer& layer, const Picture& picture, float opacity, Target& target, Blend blend, Mix mix) {
    const float width = picture.width * std::fabs(layer.scale) * layer.stretchX, height = picture.height * std::fabs(layer.scale) * layer.stretchY;
    if (width <= 0 || height <= 0 || opacity <= 0) return;
    // First as it is from in front, with room for a blur that goes over its edges.
    const float room = std::holds_alternative<render::MediaSource>(layer.source) ? 0 : 2 * layer.blur * kBlurReach;  // as drawFlat() adds
    const float wide = width + room, high = height + room;
    const float closeness = layer.placement ? std::clamp(layer.placement->closeness, 0.0f, kZoomRoom) : 1;
    // In steps, or a layer that grows would need another texture with every frame.
    const auto side = [&](float length) { return std::clamp(static_cast<int>(std::ceil(length * closeness * static_cast<float>(height_) / kFaceStep)), 1, kMostFaceSteps) * static_cast<int>(kFaceStep); };
    const auto face = pool_.take(side(wide), side(high));
    face->clear(0, 0, 0, 0);
    render::Matrix filling;
    filling.numbers[0] = 2 / wide;
    filling.numbers[5] = 2 / high;
    filling.numbers[10] = 0;
    drawFlat(layer, picture, 1, *face, Blend::Normal, Mix::AsBlend, &filling);

    const render::Matrix inSpace = layer.placement ? view_.lensMatrix(aspect()) * layer.placement->body : render::onCanvas(layer.x, layer.y, layer.rotation, layer.tiltX, layer.tiltY, aspect());
    const render::Matrix toScreen = inSpace * render::slanted(layer.slant);
    const render::Sight sight = render::sightOf(toScreen);
    const timeline::Solid& solid = layer.solid;
    const float half = std::max(solid.depth, 0.0f) * std::fabs(layer.scale) / 2, taper = std::clamp(solid.taper, -1.0f, 1.0f);
    target.bind();
    setBlend(blend);
    if (mix == Mix::AddUp) glBlendFunc(GL_ONE, GL_ONE);
    const Program& p = solid_.use();
    setTools(p, layer.seconds, target);
    p.setTexture("face", 0, face->texture()).set("faceSize", static_cast<float>(face->width()), static_cast<float>(face->height()));
    const auto give = [&p](const char* name, const render::Vector& v) { p.set(name, v[0], v[1], v[2]); };
    give("eyeAt", sight.eye);
    give("across", sight.across);
    give("down", sight.down);
    give("ahead", sight.ahead);
    // The rows of the matrix without what the lens and the shape of the canvas do to them.
    const auto axis = [&](size_t column) {
        const float* to = toScreen.numbers.data() + column * 4;
        return render::Vector{to[0] * aspect() / 2, to[1] / 2, to[3] * (layer.placement ? 1 : render::kEye)};
    };
    give("toX", axis(0));
    give("toY", axis(1));
    // Without a camera light comes from who looks: then the sides would all be as dark.
    const render::Vector light = view_.light == render::View{}.light ? render::Vector{-0.45f, -0.8f, -0.4f} : view_.light;
    give("light", light);
    p.set("extent", wide / 2, high / 2).set("halfDepth", half).set("taper", taper).set("shade", solid.shade);
    p.setInt("side", static_cast<int>(solid.side)).setInt("back", static_cast<int>(solid.back));
    p.set("sideColor", unit(solid.sideColor.r), unit(solid.sideColor.g), unit(solid.sideColor.b)).set("backColor", unit(solid.backColor.r), unit(solid.backColor.g), unit(solid.backColor.b));
    p.set("fog", layer.placement ? view_.fog : 0).set("eye", render::kEye).set("fogColor", unit(view_.fogColor.r), unit(view_.fogColor.g), unit(view_.fogColor.b));
    p.set("opacity", opacity).set("ground", groundOf(blend));

    // Only where the box around it is seen, or all of the canvas when some of it is beside the eye.
    float left = 1, top = 1, right = -1, bottom = -1;
    for (int corner = 0; corner < 8; corner++) {
        const float larger = corner & 4 ? 1 + std::max(taper, -1.0f) : 1, x = (corner & 1 ? 1 : -1) * wide / 2 * larger, y = (corner & 2 ? 1 : -1) * high / 2 * larger, z = corner & 4 ? half : -half;
        const auto on = [&](size_t row) { return toScreen.numbers[row] * x + toScreen.numbers[4 + row] * y + toScreen.numbers[8 + row] * z + toScreen.numbers[12 + row]; };
        const float far = on(3);
        if (far < 0.05f) {
            left = top = -1;
            right = bottom = 1;
            break;
        }
        left = std::min(left, on(0) / far);
        right = std::max(right, on(0) / far);
        top = std::min(top, on(1) / far);
        bottom = std::max(bottom, on(1) / far);
    }
    const auto pixel = [](float place, int all) { return std::clamp(static_cast<int>(std::lround((place + 1) / 2 * static_cast<float>(all))), 0, all); };
    constexpr float kEdge = 0.01f;
    const int x = pixel(left - kEdge, target.width()), y = pixel(top - kEdge, target.height());
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, std::max(pixel(right + kEdge, target.width()) - x, 0), std::max(pixel(bottom + kEdge, target.height()) - y, 0));
    p.draw();
    glDisable(GL_SCISSOR_TEST);
}

void Compositor::drawFlat(const Layer& layer, const Picture& picture, float opacity, Target& target, Blend blend, Mix mix, const render::Matrix* place) {
    const float width = picture.width * std::fabs(layer.scale) * layer.stretchX, height = picture.height * std::fabs(layer.scale) * layer.stretchY;
    if (width <= 0 || height <= 0 || opacity <= 0) return;
    const GLuint field = layer.mask.shape == timeline::MaskShape::Free ? maskField(layer, width / height) : 0;
    target.bind();
    setBlend(blend);
    if (mix == Mix::AddUp) glBlendFunc(GL_ONE, GL_ONE);
    const Program& p = layer_.use();
    setTools(p, layer.seconds, target);
    setLook(p, layer.adjust, layer.filter);
    setGrading(p, layer.grading);
    p.setTexture("picture", 0, picture.texture);
    p.set("center", layer.x, layer.y).set("extent", width / 2, height / 2).set("slant", place ? 0 : layer.slant.x, place ? 0 : layer.slant.y).set("angle", layer.rotation * kRadians).set("tilt", layer.tiltX * kRadians, layer.tiltY * kRadians).set("shape", width, height);
    p.set("inSpace", place || layer.placement ? 1 : 0).set("fog", !place && layer.placement ? view_.fog : 0).set("eye", render::kEye).set("fogColor", unit(view_.fogColor.r), unit(view_.fogColor.g), unit(view_.fogColor.b));
    if (place) p.setMatrix("place", place->numbers.data());
    else if (layer.placement) p.setMatrix("place", (view_.lensMatrix(aspect()) * layer.placement->body).numbers.data());
    p.set("crop", layer.crop.left, layer.crop.top, 1 - layer.crop.left - layer.crop.right, 1 - layer.crop.top - layer.crop.bottom);
    p.set("hold", layer.hold.x, layer.hold.y, layer.hold.turn, layer.hold.zoom).set("whole", layer.aspect);
    p.set("flip", layer.flipX ? 1 : 0, layer.flipY ? 1 : 0).set("opacity", opacity).set("shown", layer.shown >= 1 ? 2 : layer.shown);
    p.set("size", width * static_cast<float>(height_), height * static_cast<float>(height_));
    // A photo keeps its edges. A shape or a text has none, so its blur needs room around it.
    const bool melts = !std::holds_alternative<render::MediaSource>(layer.source);
    const float blur = layer.blur * kBlurReach, around = melts ? 2 * blur : 0;
    p.set("blur", blur).set("melts", melts ? 1 : 0).set("more", around / width, around / height);
    const timeline::Mask& mask = layer.mask;
    p.setInt("maskShape", static_cast<int>(mask.shape)).set("maskPlace", mask.x, mask.y, mask.size, mask.rotation * kRadians);
    if (field != 0) p.setTexture("maskField", kMaskSlot, field);
    p.set("maskFeather", mask.feather).set("maskInverted", mask.inverted ? 1 : 0);
    setKey(p, layer.chroma);
    setCutOut(p, picture.cut.texture, picture.cut.width, picture.cut.height, layer.matte);
    p.set("showsMatte", layer.showsMatte ? 1 : 0);
    p.set("ground", groundOf(blend)).draw();
}

// The picture itself, much too large and blurred, behind it.
void Compositor::drawBackdrop(const Layer& layer, const Picture& picture, Target& target) {
    const int width = even(static_cast<float>(width_) / kBackdropShare), height = even(static_cast<float>(height_) / kBackdropShare);
    auto small = pool_.take(width, height), other = pool_.take(width, height);
    Layer cover;
    cover.crop = layer.crop;
    cover.hold = layer.hold;
    cover.aspect = layer.aspect;
    cover.scale = std::max(aspect() / picture.width, 1 / picture.height) * 1.1f;
    small->clear(0, 0, 0, 1);
    drawPicture(cover, picture, 1, *small, Blend::Normal);
    glDisable(GL_BLEND);
    const float reach = 0.6f + layer.backdrop * 2.4f;
    for (int pass = 0; pass < 3; pass++) {
        for (const bool across : {true, false}) {
            other->bind();
            blur_.use().setTexture("picture", 0, small->texture()).set("upsideDown", 0);
            blur_.set("reach", across ? reach / static_cast<float>(width) : 0, across ? 0 : reach / static_cast<float>(height)).draw();
            std::swap(small, other);
        }
    }
    target.bind();
    drawCopy(small->texture(), layer.opacity, Blend::Normal);
}

// All of a texture over all of what is bound.
void Compositor::drawCopy(GLuint texture, float opacity, Blend blend) {
    setBlend(blend);
    copy_.use().setTexture("picture", 0, texture).set("opacity", opacity).set("ground", groundOf(blend)).set("upsideDown", 0).draw();
}

TargetPool::Lent Compositor::withEffects(const std::vector<render::EffectNow>& effects, TargetPool::Lent picture, const Place& place) {
    for (const render::EffectNow& effect : effects) {
        const render::EffectEntry* entry = render::findEffect(effect.id);
        if (entry == nullptr) continue;
        auto changed = pool_.take(width_, height_);
        changed->clear(0, 0, 0, 0);
        glDisable(GL_BLEND);
        const Program& program = programOf("effect", *entry, effectShader);
        setTools(program.use(), effect.seconds, *changed);
        program.setTexture("picture", 0, picture->texture()).set("amount", effect.amount).set("left", effect.left);
        program.set("since", effect.since).set("count", static_cast<float>(effect.count));
        program.set("dial1", effect.dials[0]).set("dial2", effect.dials[1]).set("dial3", effect.dials[2]);
        program.set("ink", unit(effect.color.r), unit(effect.color.g), unit(effect.color.b));
        program.set("middle", place.x, place.y).set("extent", place.width, place.height).draw();
        picture = std::move(changed);
    }
    return picture;
}

// ---------------------------------------------------------------- pictures

std::optional<Compositor::Picture> Compositor::pictureOf(const Layer& layer) {
    return std::visit([&](const auto& source) -> std::optional<Picture> {
        using Kind = std::decay_t<decltype(source)>;
        if constexpr (std::is_same_v<Kind, render::MediaSource>) return mediaPicture(layer, source);
        else if constexpr (std::is_same_v<Kind, render::TextSource>) return textPicture(layer, source);
        else if constexpr (std::is_same_v<Kind, render::ShapeSource>) return shapePicture(layer, source);
        else if constexpr (std::is_same_v<Kind, render::ModelSource>) {
            if (!layer.placement) return std::nullopt;
            const Layer* const alone = &layer;
            auto target = drawBodies({&alone, 1});
            const GLuint texture = target->texture();
            return Picture{texture, aspect(), 1, std::move(target), source.size[0], source.size[1]};
        } else if constexpr (std::is_same_v<Kind, render::GroupSource>) return groupPicture(layer, source);
        else return patternPicture(layer, source);
    }, layer.source);
}

std::optional<Compositor::Picture> Compositor::mediaPicture(const Layer& layer, const render::MediaSource& source) {
    if (!source.between) {
        const media::FramePtr frame = frames_->frame(layer.clip, source.asset, source.time);
        const Target* only = textureOf(frame);
        return only == nullptr ? std::nullopt : std::optional(Picture{only->texture(), layer.width, layer.height, nullptr, 0, 0, cutOf(layer, *frame)});
    }
    const media::FramePair pair = frames_->pair(layer.clip, source.asset, source.time);
    const float part = pair.partOf(source.time);
    const Target *before = part < 1 ? textureOf(pair.before) : nullptr, *after = part > 0 ? textureOf(pair.after) : nullptr;
    if (before == nullptr || after == nullptr) {
        const Target* only = before == nullptr ? after : before;
        return only == nullptr ? std::nullopt : std::optional(Picture{only->texture(), layer.width, layer.height, nullptr, 0, 0, cutOf(layer, before == nullptr ? *pair.after : *pair.before)});
    }
    auto made = between_.draw(layer.clip, {pair.before, *before}, {pair.after, *after}, part, std::max(width_, height_));
    const GLuint texture = made->texture();
    // The matte goes the ways of its picture, or its edge would stand still while the picture moves on.
    Cut cut = cutOf(layer, *pair.before);
    const Cut next = cutOf(layer, *pair.after);
    if (cut.texture != 0 && next.texture != 0) {
        cut.target = between_.drawAlike(layer.clip, cut.texture, next.texture, cut.width, cut.height);
        cut.texture = cut.target->texture();
    }
    return Picture{texture, layer.width, layer.height, std::move(made), 0, 0, std::move(cut)};
}

const Target* Compositor::textureOf(const media::FramePtr& frame) {
    if (!frame) return nullptr;
    Kept& kept = kept_[frame.get()];
    kept.used = true;
    // The address may be that of a frame that is gone.
    if (kept.of.lock() != frame) {
        if (!import(*frame, kept)) return nullptr;
        kept.of = frame;
        reading_.back().push_back(frame);
    }
    return kept.target.get();
}

Compositor::Cut Compositor::cutOf(const Layer& layer, const media::Frame& frame) {
    const media::MattePtr matte = layer.matte ? frames_->matte(layer.matte->path, frame.time) : nullptr;
    if (!matte) return {};
    Kept& kept = kept_[matte.get()];
    kept.used = true;
    if (kept.of.lock() != matte) {
        kept.texture = Texture(matte->width, matte->height, matte->alpha.data());
        kept.of = matte;
    }
    return {kept.texture.id(), matte->width, matte->height, nullptr};
}

bool Compositor::import(const media::Frame& frame, Kept& kept) {
    const float most = static_cast<float>(std::max(width_, height_)) * kZoomRoom;
    const auto width = static_cast<float>(frame.shownWidth()), height = static_cast<float>(frame.shownHeight());
    const float scale = std::min(1.0f, most / std::max(width, height));
    if (!kept.target || kept.target->width() != even(width * scale) || kept.target->height() != even(height * scale)) kept.target = pool_.take(even(width * scale), even(height * scale));
    kept.target->bind();
    glDisable(GL_BLEND);
    const auto draw = [&](const Program& program, GLuint texture, GLenum kind) {
        program.use().setTexture("picture", 0, texture, kind).setInt("quarterTurns", frame.rotation / 90);
        program.set("used", frame.usedWidth, frame.usedHeight).set("upsideDown", 0).draw();
        glBindTexture(kind, 0);
    };
    if (const Pixels* pixels = frame.pixels()) {
        const Texture texture(*pixels);
        kept.target->bind();
        draw(import_, texture.id(), GL_TEXTURE_2D);
        return true;
    }
    const HardwareTexture texture(frame.hardwareBuffer());
    if (texture.id() == 0) return false;
    draw(importExternal_, texture.id(), HardwareTexture::kKind);
    return true;
}

Compositor::Kept& Compositor::keep(const std::shared_ptr<const Pixels>& pixels) {
    Kept& kept = kept_[pixels.get()];
    kept.used = true;
    if (kept.of.lock() != pixels) {
        kept.texture = Texture(*pixels);
        kept.of = pixels;
    }
    return kept;
}

std::optional<Compositor::Picture> Compositor::textPicture(const Layer& layer, const render::TextSource& source) {
    if (!layer.words.empty() || !layer.letters.empty()) return movedPieces(layer, source);
    const auto [pixels, density] = text_.paint(source, height_);
    if (!pixels || pixels->empty()) return std::nullopt;
    const float scale = 1 / density;
    return Picture{keep(pixels).texture.id(), static_cast<float>(pixels->width) * scale, static_cast<float>(pixels->height) * scale, nullptr, 0, 0};
}

Compositor::Picture Compositor::movedPieces(const Layer& layer, const render::TextSource& source) {
    render::TextSource part = source;
    part.part = render::TextSource::Part::Letters;
    const auto [letters, density] = text_.paint(part, height_);
    if (!letters || letters->empty()) return {};
    const auto wide = static_cast<float>(letters->width), high = static_cast<float>(letters->height);
    const float size = source.style.size * density, room = size * kPieceRoom;
    // In pixels of the letters, of which the target has fewer when it would get too large.
    const auto width = static_cast<float>(even(wide + 2 * room)), height = static_cast<float>(even(high + 2 * room));
    const float fits = std::min(1.0f, static_cast<float>(kLargestText) / std::max(width, height));
    auto target = pool_.take(even(width * fits), even(height * fits));
    target->clear(0, 0, 0, 0);
    setBlend(Blend::Normal);
    const Color flash = source.style.highlight;
    // Everything in heights of the target, from its middle.
    const auto draw = [&](GLuint texture, const render::TextPiece& piece, const render::Pose& pose) {
        const float w = piece.right - piece.left, h = piece.bottom - piece.top;
        const float x = piece.x - wide / 2 + pose.x * size, y = piece.y - high / 2 + pose.y * size;
        // A piece turns around the middle of its letters, which is not that of its place in the picture.
        const float wider = pose.scale * pose.stretchX, higher = pose.scale * pose.stretchY;
        const float angle = pose.rotation * kRadians, dx = ((piece.left + piece.right) / 2 - piece.x) * wider, dy = ((piece.top + piece.bottom) / 2 - piece.y) * higher;
        const Program& p = piece_.use().setTexture("picture", 0, texture).set("aspect", width / height).set("angle", angle);
        p.set("center", (x + dx * std::cos(angle) - dy * std::sin(angle)) / height, (y + dx * std::sin(angle) + dy * std::cos(angle)) / height);
        p.set("extent", w * wider / height / 2, h * higher / height / 2).set("lean", pose.lean).set("tilt", pose.tiltX * kRadians, pose.tiltY * kRadians);
        p.set("part", piece.left / wide, piece.top / high, w / wide, h / high).set("opacity", std::clamp(pose.opacity, 0.0f, 1.0f));
        p.set("blur", pose.blur * size * 0.5f / std::max(w, 1.0f), pose.blur * size * 0.5f / std::max(h, 1.0f)).set("shown", pose.shown).set("slip", pose.slipX, pose.slipY);
        // Squares and grains have the same size in every piece.
        const float square = pose.blocks * size * 0.35f, grain = size / 24;
        p.set("split", pose.split * size / std::max(w, 1.0f)).set("squares", square / std::max(w, 1.0f), square / std::max(h, 1.0f)).set("dissolved", pose.dissolved).set("grains", w / grain, h / grain);
        p.set("flash", unit(flash.r), unit(flash.g), unit(flash.b), pose.flash).draw();
    };
    if (source.style.box.a > 0) {
        part.part = render::TextSource::Part::Box;
        const std::shared_ptr<const Pixels> box = text_.paint(part, height_).pixels;
        if (box && !box->empty()) draw(keep(box).texture.id(), {0, 0, 0, 0, wide, high, wide / 2, high / 2}, {});
        target->bind();
    }
    const GLuint texture = keep(letters).texture.id();
    target->bind();
    setBlend(Blend::Normal);
    for (const render::TextPiece& piece : text_.pieces(source, height_, !layer.letters.empty())) {
        render::Pose pose;
        if (const auto word = static_cast<size_t>(piece.word); word < layer.words.size()) pose = layer.words[word];
        if (const auto letter = static_cast<size_t>(piece.letter); piece.letter >= 0 && letter < layer.letters.size()) {
            const render::Pose& own = layer.letters[letter];
            pose = render::together(pose, own);
        }
        if (pose.opacity > 0 && pose.scale > 0) draw(texture, piece, pose);
    }
    const float scale = 1 / density;
    const GLuint drawn = target->texture();
    return Picture{drawn, width * scale, height * scale, std::move(target), wide * scale, high * scale};
}

TargetPool::Lent Compositor::drawShape(const render::ShapeSource& source, float density) {
    const auto side = [density](float length) { return std::clamp(even(length * density), 8, kLargestPicture); };
    auto single = pool_.take(side(source.width), side(source.height));
    single->clear(0, 0, 0, 0);
    glDisable(GL_BLEND);
    const ShapeBands bands(source, density);
    const Texture numbers(bands.numbers);
    single->bind();
    const Program& p = shape_.use().set("extent", source.width / 2, source.height / 2).set("upsideDown", 0).setTexture("edges", 0, numbers.id());
    p.setInt("fill", static_cast<int>(source.fill)).setInt("hasArea", bands.edges.empty() ? 0 : 1).setInt("hasLine", bands.line.empty() ? 0 : 1);
    const auto setColor = [&p](const char* name, Color c) { p.set(name, unit(c.r), unit(c.g), unit(c.b), unit(c.a)); };
    setColor("first", source.color);
    setColor("second", source.second);
    setColor("strokeColor", source.strokeColor);
    p.set("direction", std::sin(source.gradient * kRadians), std::cos(source.gradient * kRadians));
    p.set("stroke", source.stroke).set("dash", source.dash).set("glow", source.glow).set("glowReach", render::kGlowReach);
    glEnable(GL_SCISSOR_TEST);
    for (size_t i = 0; i < bands.all.size(); i++) {
        const ShapeBands::Band& band = bands.all[i];
        const auto rowOf = [&](size_t number) { return static_cast<int>(static_cast<size_t>(single->height()) * number / bands.all.size()); };
        glScissor(0, rowOf(i), single->width(), rowOf(i + 1) - rowOf(i));
        p.setInt("areaFrom", band.areaFrom).setInt("areaCount", band.areaCount).setInt("lineFrom", band.lineFrom).setInt("lineCount", band.lineCount).draw();
    }
    glDisable(GL_SCISSOR_TEST);
    if (source.isSingle()) return single;

    auto all = pool_.take(side(source.allWidth), side(source.allHeight));
    all->clear(0, 0, 0, 0);
    setBlend(Blend::Normal);
    const float height = source.allHeight;
    piece_.use().setTexture("picture", 0, single->texture()).set("aspect", source.allWidth / height).set("tilt", 0, 0).set("part", 0, 0, 1, 1).set("blur", 0, 0);
    piece_.set("lean", 0).set("shown", 1).set("slip", 0, 0).set("split", 0).set("squares", 0, 0).set("dissolved", 0).set("flash", 0, 0, 0, 0);
    // The first copy lies on top.
    for (auto copy = source.copies.rbegin(); copy != source.copies.rend(); ++copy) {
        if (copy->scale <= 0 || copy->opacity <= 0) continue;
        piece_.set("center", copy->x / height, copy->y / height).set("extent", source.width * copy->scale / height / 2, source.height * copy->scale / height / 2);
        piece_.set("angle", copy->turn * kRadians).set("opacity", copy->opacity).draw();
    }
    return all;
}

std::optional<Compositor::Picture> Compositor::shapePicture(const Layer& layer, const render::ShapeSource& source) {
    if (source.area.empty() && source.line.empty()) return std::nullopt;
    const float density = std::max(layer.scale * layer.stretched(), 0.01f) * finer(layer) * static_cast<float>(height_);
    KeptShape& kept = keptShapes_[layer.clip];
    kept.used = true;
    if (!kept.target || kept.density != density || !(kept.source == source)) {
        kept.target.reset();
        kept.target = drawShape(source, density);
        kept.source = source;
        kept.density = density;
    }
    return Picture{kept.target->texture(), source.allWidth, source.allHeight, nullptr, 0, 0};
}

std::optional<Compositor::Picture> Compositor::patternPicture(const Layer& layer, const render::PatternSource& source) {
    const render::PatternEntry* entry = render::findPattern(source.pattern);
    if (entry == nullptr) return std::nullopt;
    auto target = pool_.take(width_, height_);
    target->bind();
    glDisable(GL_BLEND);
    const Program& program = programOf("pattern", BentPattern(*entry, render::findWarp(source.warp)), patternShader);
    setTools(program.use(), source.seconds, *target);
    for (const auto& [name, ink] : {std::pair{"first", source.first}, {"second", source.second}, {"third", source.third}}) program.set(name, unit(ink.r), unit(ink.g), unit(ink.b));
    program.set("dial1", source.dials[0]).set("dial2", source.dials[1]).set("dial3", source.dials[2]);
    program.set("zoom", source.zoom).set("turn", source.turn).set("line", source.line).set("glow", source.glow);
    program.set("bend", source.bend).set("bendSize", source.bendSize).draw();
    const GLuint texture = target->texture();
    return Picture{texture, layer.width, layer.height, std::move(target), 0, 0};
}

// The same work on another canvas, which is empty and see-through. Fingers take hold of the group, not of what is in it.
std::optional<Compositor::Picture> Compositor::groupPicture(const Layer& layer, const render::GroupSource& source) {
    constexpr float kEnlarged = 1.2f;  // up to which nobody sees that it was drawn smaller
    constexpr int kLargest = 4096;
    TargetPool::Lent canvas = std::move(canvas_);
    std::vector<render::Outline> outlines = std::move(outlines_);
    outlines_.clear();
    const render::View view = view_;
    const Color background = std::exchange(background_, Color{0, 0, 0, 0});
    const int width = width_, height = height_;
    // Bodies stand in a room that has the size of the canvas.
    const auto enlarge = [&] {
        if (std::max(width_, height_) * 2 > kLargest || render::hasBodies(*source.plan)) return false;
        width_ *= 2;
        height_ *= 2;
        return true;
    };
    // A mask and a crop are measured by the canvas.
    std::optional<render::FramePlan> withRoom;
    if (layer.mask.shape == timeline::MaskShape::None && layer.crop == timeline::Crop{}) withRoom = render::planWithRoom(*source.plan, aspect(), 2);
    if (withRoom && !enlarge()) withRoom.reset();
    if (layer.scale * layer.stretched() * finer(layer) > kEnlarged) (void)enlarge();  // seen large, it is drawn finer
    const render::FramePlan& plan = withRoom ? *withRoom : *source.plan;
    const float room = withRoom ? 2.0f : 1.0f;
    canvas_ = pool_.take(width_, height_);
    canvas_->clear(0, 0, 0, 0);
    view_ = plan.view;
    carryOutAll(plan.steps);
    TargetPool::Lent drawn = std::exchange(canvas_, std::move(canvas));
    width_ = width;
    height_ = height;
    background_ = background;
    view_ = view;
    outlines_ = std::move(outlines);
    const GLuint texture = drawn->texture();
    return Picture{texture, layer.width * room, layer.height * room, std::move(drawn), layer.width, layer.height};
}

// ---------------------------------------------------------------- bodies

size_t Compositor::carryOutBodies(const std::vector<render::Step>& steps, size_t first) {
    std::vector<const Layer*> together;
    for (size_t i = first; i < steps.size(); i++) {
        const Layer* layer = plainBody(steps[i]);
        if (layer == nullptr) break;
        together.push_back(layer);
    }
    if (together.size() < 2) return first;
    for (const Layer* layer : together) {
        const render::Vector& size = std::get<render::ModelSource>(layer->source).size;
        const render::Placement& at = *layer->placement;
        outlines_.push_back({layer->clip, at.x, at.y, size[0] * layer->scale * at.closeness, size[1] * layer->scale * at.closeness, at.rotation(), at.closeness, {}});
    }
    const auto drawn = drawBodies(together);
    canvas_->bind();
    drawCopy(drawn->texture(), 1, Blend::Normal);
    return first + together.size();
}

TargetPool::Lent Compositor::drawBodies(std::span<const Layer* const> layers) {
    // Their pictures first, which are drawn elsewhere.
    for (const Layer* layer : layers) {
        const auto& source = std::get<render::ModelSource>(layer->source);
        if (source.picture) (void)mediaPicture(*layer, *source.picture);
    }
    if (!room_) room_ = std::make_unique<Room>(width_, height_);
    room_->begin();
    for (const Program* program : {&body_, &surface_}) {
        program->use().setMatrix("screen", view_.lensMatrix(aspect()).numbers.data()).set("light", view_.light[0], view_.light[1], view_.light[2]).set("ambience", view_.ambience);
        program->set("fog", view_.fog).set("eye", render::kEye).set("fogColor", unit(view_.fogColor.r), unit(view_.fogColor.g), unit(view_.fogColor.b));
    }
    surface_.setMatrix("scene", view_.matrix.numbers.data());
    // What one can see through comes last, and hides nothing.
    for (const bool seeThrough : {false, true}) {
        if (seeThrough) setBlend(Blend::Normal);
        else glDisable(GL_BLEND);
        glDepthMask(seeThrough ? GL_FALSE : GL_TRUE);
        for (const Layer* layer : layers) drawBody(*layer, std::get<render::ModelSource>(layer->source), seeThrough);
    }
    glDepthMask(GL_TRUE);
    glBindVertexArray(vertices_);
    auto target = pool_.take(width_, height_);
    room_->copyTo(*target);
    return target;
}

void Compositor::drawBody(const Layer& layer, const render::ModelSource& source, bool seeThrough) {
    const std::shared_ptr<const model::Mesh> form = model::meshOf(source.form);
    const media::ModelPtr file = form ? nullptr : frames_->model(source.asset);
    const model::Mesh* mesh = form ? form.get() : file ? &file->mesh : nullptr;
    if (mesh == nullptr) return;
    KeptBody& kept = keptBodies_[mesh];
    kept.used = true;
    if (!kept.body) {
        kept.of = form ? std::shared_ptr<const void>(form) : std::shared_ptr<const void>(file);
        kept.body = std::make_unique<Body>(*mesh);
        for (size_t i = 0; file && i < file->pictures.size(); i++) kept.pictures.push_back(file->pictures[i] ? Texture(*file->pictures[i], Texture::Alpha::AsIs) : Texture());
        for (const Texture& picture : kept.pictures) picture.repeat();
    }
    GLuint cover = 0;
    if (source.picture) {
        const media::FramePtr frame = frames_->frame(layer.clip, source.picture->asset, source.picture->time);
        const auto found = kept_.find(frame.get());
        if (frame && found != kept_.end() && found->second.target) cover = found->second.target->texture();
    }
    const float size = std::max(std::fabs(layer.scale), 0.0001f);
    const bool isMirrored = layer.flipX != layer.flipY;
    for (const Program* program : {&body_, &surface_}) {
        program->use().setMatrix("body", layer.placement->body.numbers.data());
        // Mirrored it would show its inside; the light does not mind.
        program->set("stretch", source.size[0] * size * (layer.flipX ? -1 : 1), source.size[1] * size * (layer.flipY ? -1 : 1), source.size[2] * size);
    }
    const Color ink = source.color;
    for (const model::Part& part : mesh->parts) {
        const bool isSeeThrough = part.isSeeThrough || part.color[3] < 1;
        // Of hair and leaves most is not see-through at all, and hides what is behind it: that is drawn with the rest.
        const bool isSolidPart = isSeeThrough && !seeThrough && part.isPhysical && part.color[3] >= kSolid;
        if (isSeeThrough != seeThrough && !isSolidPart) continue;
        const Program& program = part.isPhysical ? surface_ : body_;
        program.use().set("ink", part.color[0] * unit(ink.r), part.color[1] * unit(ink.g), part.color[2] * unit(ink.b), part.color[3]);
        if (part.isPhysical) {
            setSurface(part, kept, cover, source.shine);
            program.set("solid", seeThrough ? 0.0f : 1.0f).set("cutoff", isSolidPart ? kSolid : part.cutoff);
        } else {
            if (cover != 0) body_.setTexture("picture", 0, cover);
            body_.set("hasPicture", cover != 0 ? 1 : 0).set("shine", form ? source.shine : part.shine * source.shine / kUsualShine);
        }
        if (part.isTwoSided) glDisable(GL_CULL_FACE);
        else glEnable(GL_CULL_FACE);
        glFrontFace(isMirrored ? GL_CCW : GL_CW);  // y goes down here
        kept.body->draw(part);
    }
    glDisable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
}

// What pictures and numbers say about how light meets it. The surface program is the current one.
void Compositor::setSurface(const model::Part& part, const KeptBody& kept, GLuint cover, float shine) const {
    using model::Map;
    struct Slot {
        Map map;
        const char *picture, *has;
    };
    constexpr Slot kSlots[] = {{Map::Color, "picture", "hasPicture"}, {Map::Normal, "normals", "hasNormals"}, {Map::Roughness, "roughs", "hasRoughs"},
                               {Map::Metal, "metals", "hasMetals"}, {Map::Occlusion, "shades", "hasShades"}, {Map::Glow, "glows", "hasGlows"}};
    for (const Slot& slot : kSlots) {
        const auto place = static_cast<size_t>(part.map(slot.map).picture);  // none is beyond all
        const GLuint own = place < kept.pictures.size() ? kept.pictures[place].id() : 0;
        const GLuint picture = slot.map == Map::Color && cover != 0 ? cover : own;
        surface_.setTexture(slot.picture, static_cast<int>(slot.map), picture).set(slot.has, picture != 0 ? 1.0f : 0.0f);
    }
    const auto from = [&](const char* name, Map map) {
        const int channel = part.map(map).channel;
        surface_.set(name, channel == 0 ? 1.0f : 0.0f, channel == 1 ? 1.0f : 0.0f, channel == 2 ? 1.0f : 0.0f);
    };
    from("roughFrom", Map::Roughness);
    from("metalFrom", Map::Metal);
    surface_.set("isCover", cover != 0 ? 1.0f : 0.0f).set("roughness", part.roughness).set("metal", part.metal).set("relief", part.relief).set("occlusion", part.occlusion);
    surface_.set("glow", part.glow[0], part.glow[1], part.glow[2]).set("unlit", part.isUnlit ? 1.0f : 0.0f).set("polish", shine / kUsualShine);
    glActiveTexture(GL_TEXTURE0);
}

// ---------------------------------------------------------------- uniforms

void Compositor::setTools(const Program& program, float seconds, const Target& target) const {
    program.set("time", seconds).set("aspect", static_cast<float>(target.width()) / static_cast<float>(target.height()));
    program.set("size", static_cast<float>(target.width()), static_cast<float>(target.height())).set("upsideDown", 0);
}

void Compositor::setLook(const Program& p, const timeline::Adjustments& a, const timeline::Styled& filter) const {
    p.set("exposure", a.exposure).set("contrast", a.contrast).set("saturation", a.saturation).set("temperature", a.temperature).set("tint", a.tint);
    p.set("highlights", a.highlights).set("shadows", a.shadows).set("fade", a.fade).set("vignette", a.vignette).set("sharpness", a.sharpness).set("grain", a.grain);
    const render::FilterEntry* entry = render::findFilter(filter.id);
    const render::Grade grade = entry == nullptr ? render::Grade{} : entry->grade;
    const std::pair<const char*, render::Rgb> colors[] = {{"lift", grade.lift}, {"gamma", grade.gamma}, {"gain", grade.gain}, {"halo", grade.halo}, {"redFrom", grade.red},
                                                          {"greenFrom", grade.green}, {"blueFrom", grade.blue}, {"shadowTint", grade.shadows}, {"highlightTint", grade.highlights}};
    for (const auto& [name, rgb] : colors) p.set(name, rgb.r, rgb.g, rgb.b);
    p.set("gradeContrast", grade.contrast).set("gradeSaturation", grade.saturation).set("curve", grade.curve).set("vibrance", grade.vibrance);
    p.set("density", grade.density).set("skinSpared", grade.skin).set("gradeGrain", grade.grain);
    p.set("gradeAmount", entry == nullptr ? 0 : filter.amount);
}

GLuint Compositor::tonesOf(const timeline::Grading& grading) {
    for (KeptTones& kept : tones_) {
        if (kept.curves != grading.curves || kept.hues != grading.hues) continue;
        kept.used = true;
        return kept.texture.id();
    }
    // The first row has the curves of all three colors, with the one for all in them; the second one the hues.
    std::vector<float> numbers;
    numbers.reserve(kToneSteps * 2 * 3);
    const auto part = [](int i) { return static_cast<float>(i) / (kToneSteps - 1); };
    const timeline::ToneCurve& all = grading.curves[static_cast<size_t>(timeline::ToneOf::All)];
    for (int i = 0; i < kToneSteps; i++) {
        for (const timeline::ToneOf one : {timeline::ToneOf::Red, timeline::ToneOf::Green, timeline::ToneOf::Blue}) numbers.push_back(timeline::toneAt(all, timeline::toneAt(grading.curves[static_cast<size_t>(one)], part(i))));
    }
    for (int i = 0; i < kToneSteps; i++) {
        const timeline::HueShift shift = timeline::shiftAt(grading, part(i) * 360);
        numbers.insert(numbers.end(), {shift.hue, shift.saturation, shift.lightness});
    }
    tones_.push_back({grading.curves, grading.hues, Texture::smooth(numbers, kToneSteps, 2)});
    return tones_.back().texture.id();
}

void Compositor::setGrading(const Program& p, const timeline::Grading& grading) {
    const bool curved = grading.curves != timeline::ToneCurves{}, shifted = grading.hues != timeline::Grading{}.hues;
    p.setInt("curved", curved ? 1 : 0).setInt("shifted", shifted ? 1 : 0).setTexture("tones", kTonesSlot, curved || shifted ? tonesOf(grading) : 0);
    const media::LutPtr lut = grading.lut == timeline::AssetId::None || grading.lutAmount <= 0 ? nullptr : frames_->lut(grading.lut);
    GLuint table = 0;
    if (lut) {
        auto kept = std::find_if(luts_.begin(), luts_.end(), [&](const KeptLut& one) { return one.of == lut; });
        if (kept == luts_.end()) kept = luts_.insert(kept, KeptLut{lut, Texture::smooth(lut->rgb, lut->size, lut->size, lut->size)});
        kept->used = true;
        table = kept->texture.id();
        p.set("lutSize", static_cast<float>(lut->size)).set("lutFrom", lut->from[0], lut->from[1], lut->from[2]).set("lutTo", lut->to[0], lut->to[1], lut->to[2]);
    }
    // Also without one: two kinds of textures in one slot are an error, though only one is read.
    p.set("lutAmount", lut ? grading.lutAmount : 0).setTexture("lut", kLutSlot, table, GL_TEXTURE_3D);
}

template <typename Entry>
const Program& Compositor::programOf(const char* kind, const Entry& entry, std::string (*source)(const Entry&)) {
    KeptProgram& kept = programs_[std::string(kind) + '/' + std::string(entry.id)];
    kept.used = painting_;
    if (!kept.program) kept.program = std::make_unique<Program>(kCanvasVertex, source(entry));
    return *kept.program;
}

// One look through all transitions would keep more than a hundred. Those of the last pictures stay, however many they are.
void Compositor::forgetOldPrograms() {
    while (programs_.size() > kMostPrograms) {
        const auto oldest = std::min_element(programs_.begin(), programs_.end(), [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        if (oldest->second.used + 1 >= painting_) return;
        programs_.erase(oldest);
    }
}

}  // namespace kortavo::gl
