#include <array>
#include <cmath>

#include "timeline/slant.h"
#include "ui/key_lane.h"
#include "ui/layer_drag.h"
#include "ui/pad_panel.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::Transform;

constexpr float kFine = 0.2f;       // of the way of the finger
constexpr float kDoubling = 110;    // units a finger goes to make the layer twice as large
constexpr float kStickSize = 0.03f;  // doublings
constexpr float kUpright = 0.5f;    // degrees: turned further, its width is not that on the canvas
constexpr float kMapPart = 0.56f;   // of the pad, for the canvas in the middle of it

constexpr PadWay kTurn{PadWay::Kind::Turn, "Rotate", "", {"rotation", ""}};
constexpr PadWay kTilt{PadWay::Kind::Tilt, "Tilt", "", {"tilt-y", "tilt-x"}, 180};
constexpr PadWay kSkew{PadWay::Kind::Slant, "Skew", "", {"slant-x", "slant-y"}, timeline::kMostSlant};
constexpr PadWay kDepth{PadWay::Kind::Slide, "Depth", "", {"z", ""}, 3};

// Where the layer is, how large and how turned: one large pad for the finger, which so never covers the picture. What the
// finger does there is chosen above it, how it does it on the left, and the exact values stand between them.
class TransformPanel final : public PadPanel {
public:
    explicit TransformPanel(Desk& desk) : PadPanel(desk), drag_(desk.session()), lane_(desk.session()) {}

    std::string_view title() const override { return "Transform"; }
    float height() const override { return 384; }

    void draw(Painter& p, Rect rect) override {
        sticks_ = session().tools().preferences.get().layerSnapping;
        pace_ = fine_ ? kFine : 1;
        drawTabs(p, rect.cutTop(p.u(34)));
        rect.cutTop(p.u(6));
        lane_.draw(p, rect.cutBottom(p.u(KeyLane::kHeight)));
        rect.cutBottom(p.u(4));
        drawActions(p, rect.cutBottom(p.u(34)));
        rect.cutBottom(p.u(8));
        if (tab_ == Tab::Look) return drawLook(p, rect);
        drawValues(p, rect.cutTop(p.u(50)));
        rect.cutTop(p.u(4));
        drawSwitches(p, rect.cutLeft(p.u(48)));
        rect.cutLeft(p.u(8));
        drawSurface(p, rect);
    }

    // The middle, which everything is done from.
    void drawOver(Painter& p, const Rect& movie) override {
        PadPanel::drawOver(p, movie);
        drag_.drawGuides(p, movie);
        const render::Outline* layer = outline();
        if (layer == nullptr) return;
        const Point middle{movie.center().x + layer->x * movie.h, movie.center().y + layer->y * movie.h};
        if (along_ != Along::Free && tab_ == Tab::Move) {
            const bool isX = along_ == Along::X;
            p.canvas.line({isX ? movie.x : middle.x, isX ? middle.y : movie.y}, {isX ? movie.right() : middle.x, isX ? middle.y : movie.bottom()}, color::accent.withAlpha(0.6f), p.u(1));
        }
        for (const auto& [ink, wide] : {std::pair{Color{0, 0, 0, 140}, 3.0f}, {color::accent, 1.4f}}) {
            p.canvas.line({middle.x - p.u(7), middle.y}, {middle.x + p.u(7), middle.y}, ink, p.u(wide));
            p.canvas.line({middle.x, middle.y - p.u(7)}, {middle.x, middle.y + p.u(7)}, ink, p.u(wide));
        }
    }

private:
    enum class Tab { Move, Scale, Rotate, Tilt, Skew, Look };
    using Along = LayerDrag::Along;
    using Ids = std::vector<std::string_view>;

    // A body has a width, a height and a thickness of its own instead of being stretched.
    bool isBody() const { return clip().as<timeline::ModelContent>() != nullptr; }
    std::string_view wide() const { return isBody() ? "model-width" : "stretch-x"; }
    std::string_view high() const { return isBody() ? "model-height" : "stretch-y"; }

    const render::Outline* outline() const {
        for (const render::Outline& layer : session().stage().outlines()) {
            if (layer.clip == clip().id) return &layer;
        }
        return nullptr;
    }

    // To a place on the canvas, also when it is pinned to something.
    timeline::Carry carry() const { return render::carryAt(session().project(), clip(), session().playhead()); }
    static void putAt(Transform& t, Micros at, const timeline::Carry& carry, float x, float y) {
        const auto [ownX, ownY] = carry.own(x, y);
        t.x.set(at, ownX);
        t.y.set(at, ownY);
    }

    // ---------------------------------------------------------------- around the pad

    void drawTabs(Painter& p, Rect rect) {
        struct Named {
            Tab tab;
            std::string_view label;
        };
        static constexpr std::array<Named, 6> kTabs{{{Tab::Move, "Move"}, {Tab::Scale, "Scale"}, {Tab::Rotate, "Rotate"}, {Tab::Tilt, "Tilt"}, {Tab::Skew, "Skew"}, {Tab::Look, "Look"}}};
        const auto count = static_cast<float>(kTabs.size() - (isBody() ? 1 : 0));
        const float gap = p.u(5), width = (rect.w - gap * (count - 1)) / count;
        for (const Named& each : kTabs) {
            if (each.tab == Tab::Skew && isBody()) continue;
            p.chip(rect.cutLeft(width), each.label, each.tab == tab_, [this, to = each.tab] {
                tab_ = to;
                rows_ = {};
            });
            rect.cutLeft(gap);
        }
    }

    Ids idsOf(Tab tab) const {
        switch (tab) {
            case Tab::Move: return {"x", "y", "z"};
            case Tab::Scale: return {"scale", wide(), high()};
            case Tab::Rotate: return {"rotation"};
            case Tab::Tilt: return {"tilt-x", "tilt-y"};
            case Tab::Skew: return {"slant-x", "slant-y"};
            case Tab::Look: break;
        }
        return {"opacity", "blur"};
    }

    void drawValues(Painter& p, Rect rect) {
        const Ids ids = idsOf(tab_);
        const float gap = p.u(8), width = (rect.w - gap * static_cast<float>(ids.size() - 1)) / static_cast<float>(ids.size());
        for (const std::string_view id : ids) {
            drawValue(p, rect.cutLeft(width), timeline::property(id));
            rect.cutLeft(gap);
        }
    }

    void drawSwitches(Painter& p, Rect rect) {
        const float gap = p.u(6), height = (rect.h - 2 * gap) / 3;
        const auto next = [&](Icon icon, std::string_view label, bool on, Painter::Action action) {
            const Rect place = rect.cutTop(height);
            rect.cutTop(gap);
            p.canvas.fill(place, on ? color::accent : color::raised, p.u(radius::medium));
            const Color ink = on ? color::onAccent : color::muted;
            Rect inner = place.inset(0, std::max((place.h - p.u(36)) / 2, 0.0f));
            const Rect name = inner.cutBottom(p.u(15));
            p.icon(inner, icon, ink, 18);
            p.label(name, label, Font::Small, ink, Side::Center);
            p.onTap(place, std::move(action));
        };
        next(Icon::Magnet, "Snap", sticks_, [this] { session().tools().preferences.change([](storage::Preferences& to) { to.layerSnapping = !to.layerSnapping; }); });
        next(Icon::Steady, "Fine", fine_, [this] { fine_ = !fine_; });
        if (tab_ == Tab::Move) {
            next(Icon::Pad, along_ == Along::Free ? "Free" : along_ == Along::X ? "Only X" : "Only Y", along_ != Along::Free,
                 [this] { along_ = along_ == Along::Free ? Along::X : along_ == Along::X ? Along::Y : Along::Free; });
        }
        if (tab_ == Tab::Scale) next(linked_ ? Icon::Link : Icon::Unlink, linked_ ? "Linked" : "Free", linked_, [this] { linked_ = !linked_; });
    }

    // ---------------------------------------------------------------- the pad

    void drawSurface(Painter& p, Rect rect) {
        switch (tab_) {
            case Tab::Move: {
                const Rect strip = rect.cutRight(p.u(48));
                rect.cutRight(p.u(8));
                drawPad(p, strip, kDepth);
                name(p, strip, "Depth");
                drawMap(p, rect, "Swipe to move");
                return noteFingers(p, rect, {.begin = [this](Point) { drag_.begin(); },
                                             .move = [this](Point, Point delta) { drag_.move({delta.x * pace_ / movieHeight_, delta.y * pace_ / movieHeight_}, along_); },
                                             .end = [this](Point) { drag_.end(); }});
            }
            case Tab::Scale:
                drawMap(p, rect, linked_ ? "Swipe up or right to enlarge" : "Across for the width, up for the height");
                return noteFingers(p, rect, {.begin = [this](Point) { beginSize(); }, .move = [this, unit = p.view.unit](Point, Point delta) { size({delta.x / unit, delta.y / unit}); }, .end = [this](Point) { session().release(); }});
            case Tab::Rotate:
                drawPad(p, rect, kTurn);
                return name(p, rect.inset(p.u(12), 0), "Go around it", Side::Left);
            case Tab::Tilt:
                drawPad(p, rect, kTilt);
                return name(p, rect, "Swipe to tilt into the depth");
            case Tab::Skew:
                drawPad(p, rect, kSkew);
                return name(p, rect, "Swipe to skew");
            case Tab::Look: return;
        }
    }

    static void name(Painter& p, const Rect& pad, std::string_view text, Side side = Side::Center) { p.label({pad.x, pad.bottom() - p.u(20), pad.w, p.u(16)}, text, Font::Small, color::faint, side); }

    // One finger as the tab says; two always move, turn and size at once.
    void noteFingers(Painter& p, const Rect& rect, Drag drag) {
        p.onDrag(rect, std::move(drag));
        p.touch.onPinch(rect, {.move = [this](const Pinch& pinch) { drag_.pinch(pinch, movieHeight_); }, .end = [this] { drag_.endPinch(); }});
    }

    // The canvas from further away, so that a layer that left it is still found.
    void drawMap(Painter& p, const Rect& rect, std::string_view hint) const {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        const Painter::Clipped clipped = p.clip(rect);
        const float aspect = session().project().canvas.aspect(), high = std::min(rect.h, rect.w / aspect) * kMapPart, width = high * aspect;
        const Rect canvas{rect.center().x - width / 2, rect.center().y - high / 2, width, high};
        const Point middle = canvas.center();
        p.canvas.fill(canvas, color::surface, 0);
        p.canvas.line({middle.x, rect.y}, {middle.x, rect.bottom()}, color::line.withAlpha(0.6f), p.u(1));
        p.canvas.line({rect.x, middle.y}, {rect.right(), middle.y}, color::line.withAlpha(0.6f), p.u(1));
        p.canvas.outline(canvas, color::faint, 0, p.u(1));
        drag_.drawGuides(p, canvas);
        const auto placeOf = [&](timeline::Point at) { return Point{middle.x + at.x * high, middle.y + at.y * high}; };
        if (const render::Outline* layer = outline()) {
            const std::array<timeline::Point, 4> corners = layer->corners();
            for (size_t i = 0; i < 4; i++) p.canvas.line(placeOf(corners[i]), placeOf(corners[(i + 1) % 4]), color::accent, p.u(1.6f));
            const Point dot = placeOf({layer->x, layer->y});
            p.canvas.fill({dot.x - p.u(4), dot.y - p.u(4), p.u(8), p.u(8)}, color::accent, p.u(4));
        }
        name(p, rect, hint);
    }

    // ---------------------------------------------------------------- its size

    void beginSize() {
        session().pause();
        locked_ = !session().mayMove(clip().id);
        size_ = {valueOf("scale"), valueOf(wide()), valueOf(high())};
        seen_.reset();
        if (const render::Outline* layer = outline()) seen_ = *layer;
        tickWhenStuck();
    }

    // How many doublings to go for `value`, which sticks at 1 and where `seen` of the canvas gets as large as `whole`.
    float doublings(float value, float by, float seen, float whole) {
        const float straight = -std::log2(std::max(value, 0.001f));
        if (const float to = stuck(by, straight, kStickSize); to != by) return to;
        return seen > 0 ? stuck(by, std::log2(whole / seen), kStickSize) : by;
    }

    void size(Point units) {
        if (locked_) return;
        const Point by{units.x * pace_ / kDoubling, -units.y * pace_ / kDoubling};
        const float aspect = session().project().canvas.aspect();
        const bool isUpright = seen_ && seen_->slant == timeline::Slant{} && std::fabs(std::remainder(seen_->rotation, 180.0f)) < kUpright;
        const float width = isUpright ? seen_->width : 0, height = isUpright ? seen_->height : 0;
        if (linked_) {
            const float wanted = by.x + by.y;
            float to = doublings(size_.scale, wanted, width, aspect);
            if (to == wanted) to = doublings(size_.scale, wanted, height, 1);
            tickWhenStuck();
            return session().tweak("pad size", [&](Clip& changed, Micros at) { setWithin(changed, "scale", at, size_.scale * std::exp2(to)); });
        }
        const float across = doublings(size_.wide, by.x, width, aspect), up = doublings(size_.high, by.y, height, 1);
        tickWhenStuck();
        session().tweak("pad stretch", [&](Clip& changed, Micros at) {
            setWithin(changed, wide(), at, size_.wide * std::exp2(across));
            setWithin(changed, high(), at, size_.high * std::exp2(up));
        });
    }

    // Into the middle, and so large that all of it is seen or all of the canvas is covered.
    void fit(bool covers) {
        const render::Outline* layer = outline();
        if (layer == nullptr) return session().say("Go to where the layer is seen first");
        const auto [halfWidth, halfHeight] = timeline::reachOf(layer->width, layer->height, layer->slant, layer->rotation);
        if (halfWidth <= 0 || halfHeight <= 0) return;
        const float across = session().project().canvas.aspect() / 2 / halfWidth, down = 0.5f / halfHeight;
        const float times = covers ? std::max(across, down) : std::min(across, down);
        apply([times, at = local(), carry = carry()](Clip& c) {
            Transform& t = c.look.transform;
            putAt(t, at, carry, 0, 0);
            setWithin(c, "scale", at, t.scale.at(at) * times);
        });
    }

    // ---------------------------------------------------------------- what a tap does

    void drawActions(Painter& p, Rect rect) {
        struct Named {
            std::string_view label;
            Painter::Action action;
            std::optional<Icon> icon = std::nullopt;  // instead of the name
        };
        std::vector<Named> all;
        const auto change = [&](std::string_view label, std::function<void(Transform&, Micros)> how, std::optional<Icon> icon = std::nullopt) {
            all.push_back({label, [this, how = std::move(how)] { apply([&how, at = local()](Clip& c) { how(c.look.transform, at); }); }, icon});
        };
        switch (tab_) {
            case Tab::Move:
                change("Center X", [carry = carry()](Transform& t, Micros at) { putAt(t, at, carry, 0, carry.carried(t.x.at(at), t.y.at(at)).y); }, Icon::CenterAcross);
                change("Center Y", [carry = carry()](Transform& t, Micros at) { putAt(t, at, carry, carry.carried(t.x.at(at), t.y.at(at)).x, 0); }, Icon::CenterDown);
                break;
            case Tab::Scale:
                all.push_back({"Fit", [this] { fit(false); }});
                all.push_back({"Fill", [this] { fit(true); }});
                break;
            case Tab::Rotate: {
                const auto quarter = [](float by) { return [by](Transform& t, Micros at) { t.rotation.set(at, std::remainder(t.rotation.at(at) + by, 360.0f)); }; };
                change("-90°", quarter(-90));
                change("+90°", quarter(90));
                change("Mirror", [](Transform& t, Micros) { t.flipX = !t.flipX; }, Icon::Flip);
                change("Flip", [](Transform& t, Micros) { t.flipY = !t.flipY; }, Icon::FlipDown);
                break;
            }
            case Tab::Tilt:
            case Tab::Skew: break;
            case Tab::Look: change("Reset everything", [](Transform& t, Micros) { t = {}; }); break;
        }
        all.push_back({"Reset", [this] {
            apply([ids = idsOf(tab_), at = local()](Clip& c) {
                for (const std::string_view id : ids) timeline::property(id).of(c)->set(at, timeline::property(id).neutral);
            });
        }, Icon::Reset});
        const float gap = p.u(8), width = (rect.w - gap * static_cast<float>(all.size() - 1)) / static_cast<float>(all.size());
        for (Named& each : all) {
            const Rect place = rect.cutLeft(width);
            if (each.icon) p.button(place, *each.icon, each.label, std::move(each.action));
            else p.button(place, each.label, std::move(each.action));
            rect.cutLeft(gap);
        }
    }

    void drawLook(Painter& p, const Rect& rect) {
        Column rows(p, rect, rows_, length_);
        for (const std::string_view id : idsOf(Tab::Look)) animate(p, rows, id);
        toggle(p, rows.row(), "Stays on the screen when a camera moves", clip().look.transform.onScreen, [](Clip& c) { c.look.transform.onScreen = !c.look.transform.onScreen; });
    }

    Tab tab_ = Tab::Move;
    Along along_ = Along::Free;
    bool fine_ = false, linked_ = true;
    LayerDrag drag_;
    KeyLane lane_;
    Scroll rows_;
    float length_ = 0;
    // While a finger sizes it: what it was, and how it was seen.
    struct Size {
        float scale = 1, wide = 1, high = 1;
    };
    Size size_;
    std::optional<render::Outline> seen_;
    bool locked_ = false;
};

}  // namespace

PanelPtr transform(Desk& desk) { return std::make_unique<TransformPanel>(desk); }

}  // namespace kortavo::ui::panels
