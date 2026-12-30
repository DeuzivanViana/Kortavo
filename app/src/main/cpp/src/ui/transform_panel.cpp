#include <array>
#include <cmath>
#include <numbers>

#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::Property;

constexpr float kDoubling = 110;                 // units a finger goes to make the clip twice as large
constexpr float kTiltPerUnit = 0.5f;             // degrees
constexpr float kStickPlace = 0.012f, kStickTurn = 2.5f, kStickSize = 0.03f;  // canvas heights, degrees, doublings
constexpr float kRound = 180;

// What a finger does on the pad: the numbers it moves, across and down.
struct Way {
    enum class Kind { Move, Size, Turn, Tilt };

    Kind kind;
    std::string_view label, hint;
    std::array<std::string_view, 2> ids;  // the second may be empty
};
constexpr std::array<Way, 4> kWays{{{Way::Kind::Move, "Move", "Drag to move", {"x", "y"}},
                                    {Way::Kind::Size, "Size", "Drag right to enlarge", {"scale", ""}},
                                    {Way::Kind::Turn, "Turn", "Drag around the middle", {"rotation", ""}},
                                    {Way::Kind::Tilt, "Tilt", "Drag to tilt", {"tilt-y", "tilt-x"}}}};

float stuck(float value, float to, float reach) { return std::fabs(value - to) <= reach ? to : value; }

// Where the clip is, how large and how turned. On sliders, or by dragging in an area; the user's choice is remembered.
class TransformPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Transform"; }
    float height() const override { return usesPad() ? 306 : 268; }

    void drawOver(Painter&, const Rect& movie) override { movieHeight_ = std::max(movie.h, 1.0f); }

    void draw(Painter& p, Rect rect) override {
        drawButtons(p, rect.cutBottom(p.u(38)));
        rect.cutBottom(p.u(6));
        if (usesPad()) return drawPadLayout(p, rect);
        Column rows(p, rect, scroll_, length_);
        for (const std::string_view id : {"scale", "rotation", "x", "y", "opacity", "tilt-x", "tilt-y", "blur"}) animate(p, rows, id);
    }

private:
    bool usesPad() const { return session().tools().preferences.get().transformPad; }

    void drawButtons(Painter& p, Rect rect) {
        const Rect layout = rect.cutLeft(p.u(44));
        p.canvas.fill(layout, color::raised, p.u(radius::medium));
        p.iconButton(layout, usesPad() ? Icon::Sliders : Icon::Pad, [this] {
            session().tools().preferences.change([](storage::Preferences& to) { to.transformPad = !to.transformPad; });
        }, color::accent);
        const float gap = p.u(8), width = (rect.w - 4 * gap) / 4;
        const auto button = [&](std::string_view text, const std::function<void(Clip&)>& change) {
            rect.cutLeft(gap);
            p.button(rect.cutLeft(width), text, [this, change] { apply(change); });
        };
        button("Center", [at = local()](Clip& c) {
            c.look.transform.x.set(at, 0);
            c.look.transform.y.set(at, 0);
        });
        button("Mirror", [](Clip& c) { c.look.transform.flipX = !c.look.transform.flipX; });
        button("Flip", [](Clip& c) { c.look.transform.flipY = !c.look.transform.flipY; });
        button("Reset", [](Clip& c) { c.look.transform = {}; });
    }

    // ---------------------------------------------------------------- by dragging

    void drawPadLayout(Painter& p, Rect rect) {
        Rect tabs = rect.cutTop(p.u(34));
        const float gap = p.u(6), width = (tabs.w - gap * (kWays.size() - 1)) / kWays.size();
        for (size_t i = 0; i < kWays.size(); i++) {
            p.chip(tabs.cutLeft(width), kWays[i].label, i == way_, [this, i] { way_ = i; });
            tabs.cutLeft(gap);
        }
        rect.cutTop(p.u(8));
        Rect values = rect.cutRight(p.u(142));
        rect.cutRight(p.u(10));
        for (const std::string_view id : kWays[way_].ids) {
            if (!id.empty()) drawValue(p, values.cutTop(p.u(54)), timeline::property(id));
        }
        p.paragraph(values.inset(0, p.u(6)), kWays[way_].hint, Font::Small, color::faint);
        drawPad(p, rect, kWays[way_]);
    }

    // Its name, the value to type, and the diamond.
    void drawValue(Painter& p, Rect rect, const Property& property) {
        const timeline::Animated& value = *property.of(clip());
        const PropertyView view(property, clip());
        const std::string shown = view.text(value.at(local()));
        p.label(rect.cutTop(p.u(18)), view.label, Font::Small, color::muted);
        rect.cutBottom(p.u(4));
        const bool isKey = value.keyAt(local()) != nullptr;
        p.iconButton(rect.cutRight(p.u(36)), isKey ? Icon::KeyframeOn : Icon::Keyframe, [this, &property, isKey] {
            session().tweak("key", [&](Clip& changed, Micros at) { switchKey(*property.of(changed), at, !isKey); });
            session().release();
        }, value.isAnimated() ? color::key : color::faint);
        p.canvas.fill(rect, color::raised, p.u(radius::medium));
        p.label(rect, shown, Font::Body, color::text, Side::Center);
        p.onTap(rect, [this, &property, view, shown] {
            session().pause();
            host().ask(Dialog::prompt(view.label, shown, "Set", [&session = session(), id = clip().id, &property, view](const std::string& text) {
                const std::optional<float> to = view.parsed(text);
                if (!to) return session.say("That is not a number");
                if (session.selection() != id || session.selected() == nullptr) return;
                session.tweak("value", [&](Clip& changed, Micros at) { property.of(changed)->set(at, *to); });
                session.release();
            }));
        });
    }

    float valueOf(std::string_view id) const { return timeline::property(id).of(clip())->at(local()); }

    void drawPad(Painter& p, const Rect& rect, const Way& way) {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        const Painter::Clipped clipped = p.clip(rect);
        const Point middle = rect.center();
        const float side = std::min(rect.w, rect.h);
        switch (way.kind) {
            case Way::Kind::Move: drawPlace(p, rect, {valueOf("x"), valueOf("y")}, 1); break;
            case Way::Kind::Tilt: drawPlace(p, rect, {valueOf("tilt-y") / 80, valueOf("tilt-x") / 80}, 1); break;
            case Way::Kind::Size: {
                p.canvas.outline(rect.centered(side * 0.4f), color::line, p.u(4), p.u(1));  // as large as it was made
                const float now = std::clamp(side * 0.4f * std::sqrt(valueOf("scale")), p.u(8), side * 0.92f);
                p.canvas.outline(rect.centered(now), color::accent, p.u(4), p.u(2));
                break;
            }
            case Way::Kind::Turn: {
                const float radius = side * 0.42f;
                for (int i = 0; i < 24; i++) {
                    const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 12, inner = radius - p.u(i % 6 == 0 ? 10 : 5);
                    p.canvas.line({middle.x + std::cos(angle) * inner, middle.y + std::sin(angle) * inner}, {middle.x + std::cos(angle) * radius, middle.y + std::sin(angle) * radius},
                                  i % 6 == 0 ? color::muted : color::line, p.u(1.2f));
                }
                const float turned = (valueOf("rotation") - 90) * std::numbers::pi_v<float> / 180;
                const Point end{middle.x + std::cos(turned) * radius, middle.y + std::sin(turned) * radius};
                p.canvas.line(middle, end, color::accent, p.u(2));
                drawDot(p, end);
                break;
            }
        }
        p.onDrag(rect, {.begin = [this, way](Point at) {
                            session().pause();
                            last_ = at;
                            start_ = {valueOf(way.ids[0]), way.ids[1].empty() ? 0 : valueOf(way.ids[1])};
                            turned_ = 0;
                        },
                        .move = [this, way, middle, unit = p.u(1)](Point at, Point delta) { drag(way, at, delta, middle, unit); },
                        .end = [this](Point) { session().release(); }});
    }

    static void drawDot(Painter& p, Point at) {
        const float side = p.u(14);
        p.canvas.fill({at.x - side / 2, at.y - side / 2, side, side}, color::accent, side / 2);
    }

    // A soft grid with the middle marked, and a dot where the clip is; `at` from -1 to 1.
    static void drawPlace(Painter& p, const Rect& rect, Point at, float reach) {
        const Point middle = rect.center();
        const float step = rect.h / 6;
        for (float way = step; way < rect.w / 2; way += step) {
            for (const float x : {middle.x - way, middle.x + way}) p.canvas.line({x, rect.y}, {x, rect.bottom()}, color::line.withAlpha(0.45f), p.u(0.8f));
        }
        for (float way = step; way < rect.h / 2; way += step) {
            for (const float y : {middle.y - way, middle.y + way}) p.canvas.line({rect.x, y}, {rect.right(), y}, color::line.withAlpha(0.45f), p.u(0.8f));
        }
        p.canvas.line({middle.x, rect.y}, {middle.x, rect.bottom()}, color::faint, p.u(1));
        p.canvas.line({rect.x, middle.y}, {rect.right(), middle.y}, color::faint, p.u(1));
        const Rect room = rect.inset(p.u(9), p.u(9));
        const auto along = [reach](float value) { return std::clamp(value / reach, -1.0f, 1.0f) / 2; };
        drawDot(p, {room.center().x + along(at.x) * room.w, room.center().y + along(at.y) * room.h});
    }

    void drag(const Way& way, Point at, Point delta, Point middle, float unit) {
        Point to = start_;
        switch (way.kind) {
            case Way::Kind::Move:  // as far as the finger goes
                to = {stuck(start_.x + delta.x / movieHeight_, 0, kStickPlace), stuck(start_.y + delta.y / movieHeight_, 0, kStickPlace)};
                break;
            case Way::Kind::Size:
                to.x = std::exp2(stuck(std::log2(std::max(start_.x, 0.001f)) + (delta.x - delta.y) / (kDoubling * unit), 0, kStickSize));
                break;
            case Way::Kind::Turn: {
                // Step by step, so that it goes on past half a turn of the finger.
                float step = (std::atan2(at.y - middle.y, at.x - middle.x) - std::atan2(last_.y - middle.y, last_.x - middle.x)) * kRound / std::numbers::pi_v<float>;
                if (step > kRound) step -= 2 * kRound;
                if (step < -kRound) step += 2 * kRound;
                turned_ += step;
                last_ = at;
                const float turned = std::remainder(start_.x + turned_, 2 * kRound);
                to.x = stuck(turned, std::round(turned / 45) * 45, kStickTurn);
                break;
            }
            case Way::Kind::Tilt:
                to = {stuck(start_.x + delta.x / unit * kTiltPerUnit, 0, kStickTurn), stuck(start_.y - delta.y / unit * kTiltPerUnit, 0, kStickTurn)};
                break;
        }
        session().tweak(std::string("pad ") + std::string(way.label), [&](Clip& changed, Micros time) {
            const auto set = [&](std::string_view id, float value) {
                if (id.empty()) return;
                const Property& property = timeline::property(id);
                property.of(changed)->set(time, std::clamp(value, property.from, property.to));
            };
            set(way.ids[0], to.x);
            set(way.ids[1], to.y);
        });
    }

    Scroll scroll_;
    float length_ = 0;
    size_t way_ = 0;
    float movieHeight_ = 1;  // on the screen
    // While a finger moves.
    Point start_, last_;
    float turned_ = 0;
};

}  // namespace

PanelPtr transform(Desk& desk) { return std::make_unique<TransformPanel>(desk); }

}  // namespace kortavo::ui::panels
