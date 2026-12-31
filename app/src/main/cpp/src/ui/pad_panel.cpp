#include "ui/pad_panel.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace kortavo::ui {
namespace {

constexpr float kDoubling = 110;                 // units a finger goes to make the clip twice as large
constexpr float kLong = 150;                     // and from the middle to the edge value, sliding
constexpr float kTiltPerUnit = 0.5f;             // degrees
constexpr float kStickPlace = 0.012f, kStickTurn = 2.5f, kStickSize = 0.03f;  // canvas heights, degrees, doublings
constexpr float kRound = 180;
constexpr float kScrubFactor = 110, kScrubTurn = 0.5f, kScrubPart = 0.005f;  // over a value: units for a doubling, degrees and parts for a unit

void drawDot(Painter& p, Point at) {
    const float side = p.u(14);
    p.canvas.fill({at.x - side / 2, at.y - side / 2, side, side}, color::accent, side / 2);
}

// A soft grid with the middle marked, and a dot where the clip is; `at` from -1 to 1.
void drawPlace(Painter& p, const Rect& rect, Point at, float reach) {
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

}  // namespace

void PadPanel::drawPadLayout(Painter& p, Rect rect, std::span<const PadWay> ways) {
    Rect tabs = rect.cutTop(p.u(34));
    const float gap = p.u(6), width = (tabs.w - gap * static_cast<float>(ways.size() - 1)) / static_cast<float>(ways.size());
    for (size_t i = 0; i < ways.size(); i++) {
        p.chip(tabs.cutLeft(width), ways[i].label, i == way_, [this, i] { way_ = i; });
        tabs.cutLeft(gap);
    }
    rect.cutTop(p.u(8));
    Rect values = rect.cutRight(p.u(142));
    rect.cutRight(p.u(10));
    for (const std::string_view id : ways[way_].ids) {
        if (!id.empty()) drawValue(p, values.cutTop(p.u(54)), timeline::property(id));
    }
    p.paragraph(values.inset(0, p.u(6)), ways[way_].hint, Font::Small, color::faint);
    drawPad(p, rect, ways[way_]);
}

// Its name, the value to type, and the diamond.
void PadPanel::drawValue(Painter& p, Rect rect, const timeline::Property& property) {
    const timeline::Animated& value = *property.of(clip());
    const PropertyView view(property, clip());
    const std::string shown = view.exact(value.at(local()));
    p.label(rect.cutTop(p.u(18)), view.label, Font::Small, color::muted);
    rect.cutBottom(p.u(4));
    const bool isKey = value.keyAt(local()) != nullptr;
    p.iconButton(rect.cutRight(p.u(36)), isKey ? Icon::KeyframeOn : Icon::Keyframe, [this, &property, isKey] {
        session().tweak("key", [&](timeline::Clip& changed, Micros at) { switchKey(*property.of(changed), at, !isKey); });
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
            session.tweak("value", [&](timeline::Clip& changed, Micros at) { property.of(changed)->set(at, *to); });
            session.release();
        }));
    });
    p.onDrag(rect, {.begin = [this, &property](Point) {
                        session().pause();
                        held_ = !session().mayMove(clip().id);
                        start_.x = property.of(clip())->at(local());
                    },
                    .move = [this, &property, view, unit = p.view.unit](Point, Point delta) {
                        if (held_) return;
                        const float step = property.unit == timeline::Unit::Factor ? 1 / kScrubFactor : property.unit == timeline::Unit::Degrees ? kScrubTurn : kScrubPart;
                        const float to = view.fromSlider(view.toSlider(start_.x) + delta.x / unit * pace_ * step);
                        session().tweak(std::string("scrub ") + std::string(property.id), [&](timeline::Clip& changed, Micros time) { setWithin(changed, property.id, time, to); });
                    },
                    .end = [this](Point) { session().release(); }}, Axis::Across);
}

void PadPanel::setWithin(timeline::Clip& clip, std::string_view id, Micros time, float value) {
    const timeline::Property& property = timeline::property(id);
    timeline::Animated& number = *property.of(clip);
    const float now = number.at(time);
    number.set(time, std::clamp(value, std::min(property.from, now), std::max(property.to, now)));
}

float PadPanel::stuck(float value, float to, float reach) {
    if (!sticks_ || std::fabs(value - to) > reach) return value;
    stuck_++;
    return to;
}

void PadPanel::tickWhenStuck() {
    if (stuck_ > stuckBefore_) session().tools().tick();
    stuckBefore_ = std::exchange(stuck_, 0);
}

void PadPanel::drawPad(Painter& p, const Rect& rect, const PadWay& way) {
    p.canvas.fill(rect, color::raised, p.u(radius::large));
    const Painter::Clipped clipped = p.clip(rect);
    const Point middle = rect.center();
    const float side = std::min(rect.w, rect.h);
    switch (way.kind) {
        case PadWay::Kind::Slant:
        case PadWay::Kind::Move: drawPlace(p, rect, {valueOf(way.ids[0]), valueOf(way.ids[1])}, way.edge); break;
        case PadWay::Kind::Tilt: drawPlace(p, rect, {valueOf(way.ids[0]), -valueOf(way.ids[1])}, way.edge); break;
        case PadWay::Kind::Slide: drawPlace(p, rect, {0, -valueOf(way.ids[0])}, way.edge); break;
        case PadWay::Kind::Size: {
            p.canvas.outline(rect.centered(side * 0.4f), color::line, p.u(4), p.u(1));  // as large as it was made
            const float now = std::clamp(side * 0.4f * std::sqrt(valueOf(way.ids[0])), p.u(8), side * 0.92f);
            p.canvas.outline(rect.centered(now), color::accent, p.u(4), p.u(2));
            break;
        }
        case PadWay::Kind::Turn: {
            const float radius = side * 0.42f;
            for (int i = 0; i < 24; i++) {
                const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 12, inner = radius - p.u(i % 6 == 0 ? 10 : 5);
                p.canvas.line({middle.x + std::cos(angle) * inner, middle.y + std::sin(angle) * inner}, {middle.x + std::cos(angle) * radius, middle.y + std::sin(angle) * radius},
                              i % 6 == 0 ? color::muted : color::line, p.u(1.2f));
            }
            const float turned = (valueOf(way.ids[0]) - 90) * std::numbers::pi_v<float> / 180;
            const Point end{middle.x + std::cos(turned) * radius, middle.y + std::sin(turned) * radius};
            p.canvas.line(middle, end, color::accent, p.u(2));
            drawDot(p, end);
            break;
        }
    }
    p.onDrag(rect, {.begin = [this, way](Point at) {
                        session().pause();
                        held_ = !session().mayMove(clip().id);
                        stuck_ = stuckBefore_ = 0;
                        last_ = at;
                        start_ = {valueOf(way.ids[0]), way.ids[1].empty() ? 0 : valueOf(way.ids[1])};
                        turned_ = 0;
                    },
                    .move = [this, way, middle, unit = p.view.unit](Point at, Point delta) { drag(way, at, delta, middle, unit); },
                    .end = [this](Point) { session().release(); }});
}

void PadPanel::drag(const PadWay& way, Point at, Point delta, Point middle, float unit) {
    if (held_) return;
    delta = {delta.x * pace_, delta.y * pace_};
    Point to = start_;
    switch (way.kind) {
        case PadWay::Kind::Move:  // as far as the finger goes
            to = {stuck(start_.x + delta.x / movieHeight_, 0, kStickPlace), stuck(start_.y + delta.y / movieHeight_, 0, kStickPlace)};
            break;
        case PadWay::Kind::Size:
            to.x = std::exp2(stuck(std::log2(std::max(start_.x, 0.001f)) + (delta.x - delta.y) / (kDoubling * unit), 0, kStickSize));
            break;
        case PadWay::Kind::Turn: {
            // Step by step, so that it goes on past half a turn of the finger.
            float step = (std::atan2(at.y - middle.y, at.x - middle.x) - std::atan2(last_.y - middle.y, last_.x - middle.x)) * kRound / std::numbers::pi_v<float>;
            if (step > kRound) step -= 2 * kRound;
            if (step < -kRound) step += 2 * kRound;
            turned_ += step * pace_;
            last_ = at;
            const float turned = std::remainder(start_.x + turned_, 2 * kRound);
            to.x = stuck(turned, std::round(turned / 45) * 45, kStickTurn);
            break;
        }
        case PadWay::Kind::Slant:  // as if the finger held the lower right corner
            to = {stuck(start_.x + delta.x / unit * kTiltPerUnit, 0, kStickTurn), stuck(start_.y + delta.y / unit * kTiltPerUnit, 0, kStickTurn)};
            break;
        case PadWay::Kind::Slide: to.x = stuck(start_.x - delta.y / (kLong * unit) * way.edge, 0, kStickPlace); break;
        case PadWay::Kind::Tilt:
            to = {stuck(start_.x + delta.x / unit * kTiltPerUnit, 0, kStickTurn), stuck(start_.y - delta.y / unit * kTiltPerUnit, 0, kStickTurn)};
            break;
    }
    tickWhenStuck();
    session().tweak(std::string("pad ") + std::string(way.label), [&](timeline::Clip& changed, Micros time) {
        setWithin(changed, way.ids[0], time, to.x);
        if (!way.ids[1].empty()) setWithin(changed, way.ids[1], time, to.y);
    });
}

}  // namespace kortavo::ui
