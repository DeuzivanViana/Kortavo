#include <array>
#include <cmath>
#include <cstdio>

#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Animated;
using timeline::Clip;
using timeline::Easing;
using timeline::Property;

constexpr float kHighest = 1.6f, kLowest = -0.6f;  // of the curve, so that it can overshoot
constexpr float kSpeedPart = 0.3f;                 // of the height, for the fastest moment

// Hundredths matter between two keyframes.
std::string secondsText(Micros time) {
    char text[24];
    std::snprintf(text, sizeof text, "%.2f s", toSeconds(time));
    return text;
}

// Every number of the clip that can move: its keyframes on a line of time, and the way between two of them as a curve.
class KeyPanel final : public ClipPanel {
public:
    explicit KeyPanel(Desk& desk) : ClipPanel(desk) {
        for (const Property& property : timeline::properties()) {
            if (property.fits(clip()) && property.of(clip())->isAnimated()) {
                property_ = &property;
                break;
            }
        }
        if (property_ == nullptr) property_ = &firstOf(clip());
    }

    std::string_view title() const override { return "Keyframes"; }
    float height() const override { return 400; }

    void draw(Painter& p, Rect rect) override {
        if (!property_->fits(clip())) property_ = &firstOf(clip());
        drawNames(p, rect.cutTop(p.u(34)));
        rect.cutTop(p.u(4));
        animate(p, rect.cutTop(p.u(Column::kRow)), *property_);
        drawTime(p, rect.cutTop(p.u(38)));
        rect.cutTop(p.u(6));
        drawWay(p, rect);
    }

private:
    static const Property& firstOf(const Clip& clip) {
        for (const Property& property : timeline::properties()) {
            if (property.fits(clip)) return property;
        }
        return timeline::properties().front();
    }
    const Animated& value() const { return *property_->of(clip()); }

    void change(const std::string& what, const std::function<void(Animated&, Micros)>& change) const {
        session().tweak(what, [&](Clip& changed, Micros at) { change(*property_->of(changed), at); });
    }

    // What moves already comes first.
    void drawNames(Painter& p, const Rect& rect) {
        std::vector<const Property*> all;
        for (const bool moving : {true, false}) {
            for (const Property& property : timeline::properties()) {
                if (property.fits(clip()) && property.of(clip())->isAnimated() == moving && PropertyView(property, clip()).exists()) all.push_back(&property);
            }
        }
        std::vector<std::string> names;
        for (const Property* property : all) {
            const PropertyView view(*property, clip());
            names.push_back((property->of(clip())->isAnimated() ? "• " : "") + (view.owner.empty() ? "" : view.owner + ": ") + view.label);
        }
        const std::vector<std::string_view> labels(names.begin(), names.end());
        const auto current = std::find(all.begin(), all.end(), property_);
        p.chips(rect, labels, static_cast<int>(current - all.begin()), names_, [this, all](int i) { property_ = all[static_cast<size_t>(i)]; });
    }

    // The clip from its beginning to its end, with the keyframes to drag.
    void drawTime(Painter& p, Rect rect) {
        const float button = p.u(34);
        const Micros start = clip().start;
        const auto step = [&](const Rect& place, Icon icon, const timeline::Keyframe* key) {
            p.iconButton(place, icon, [this, at = key == nullptr ? 0 : start + key->at] { session().seek(at); }, color::text, key != nullptr);
        };
        step(rect.cutLeft(button), Icon::Previous, value().before(local()));
        step(rect.cutRight(button), Icon::Next, value().after(local()));
        const Rect line = rect.inset(p.u(10), 0);
        const float middle = line.center().y;
        const auto length = static_cast<float>(std::max<Micros>(clip().duration, 1));
        const auto placeOf = [&](Micros at) { return line.x + line.w * std::clamp(static_cast<float>(at) / length, 0.0f, 1.0f); };
        p.canvas.fill({line.x, middle - p.u(1.5f), line.w, p.u(3)}, color::line, p.u(1.5f));
        if (!value().keys().empty()) {
            const float from = placeOf(value().keys().front().at), to = placeOf(value().keys().back().at);
            p.canvas.fill({from, middle - p.u(1.5f), to - from, p.u(3)}, color::key, p.u(1.5f));
        }
        const float now = placeOf(local());
        p.canvas.fill({now - p.u(1), line.y + p.u(4), p.u(2), line.h - p.u(8)}, color::bright, p.u(1));
        p.onDrag(line, {.begin = [this] (Point) { session().pause(); from_ = session().playhead(); },
                        .move = [this, line, length](Point, Point delta) { session().seek(std::clamp(from_ + static_cast<Micros>(delta.x / line.w * length), clip().start, clip().end() - 1)); },
                        .end = {}}, Axis::Across);
        p.onTouch(line, [this, line, length, start](Point at) { session().seek(start + std::min(static_cast<Micros>((at.x - line.x) / line.w * length), clip().duration - 1)); });
        for (const timeline::Keyframe& key : value().keys()) {
            const Rect mark = Rect{placeOf(key.at) - p.u(9), middle - p.u(9), p.u(18), p.u(18)};
            p.icon(mark, Icon::KeyframeOn, value().keyAt(local()) == &key ? color::bright : color::key, 18);
            const Rect touch = mark.inset(-p.u(5), -p.u(9));
            p.onTap(touch, [this, at = start + key.at] { session().seek(at); });
            p.onDrag(touch, {.begin = [this, at = key.at](Point) {
                                 session().pause();
                                 from_ = moved_ = at;
                             },
                             .move = [this, line, length](Point, Point delta) {
                                 const Micros to = std::clamp<Micros>(from_ + static_cast<Micros>(delta.x / line.w * length), 0, clip().duration);
                                 change("move key", [&](Animated& v, Micros) { moved_ = v.moveKey(moved_, to); });
                                 session().seek(clip().start + std::min(moved_, clip().duration - 1));
                             },
                             .end = [this](Point) { session().release(); }}, Axis::Across);
        }
    }

    // How it goes from one keyframe to the next: ready ways, and the curve with its two handles.
    void drawWay(Painter& p, Rect rect) {
        const timeline::Keyframe* key = value().segmentAt(local());
        if (key == nullptr) {
            p.paragraph(rect.inset(p.u(2), p.u(6)), value().keys().size() < 2 ? "Tap the diamond, go to another moment, and change the value: it moves from one to the other." : "Go between two keyframes to choose how the value moves there.",
                        Font::Small, color::muted);
            return;
        }
        const std::span<const timeline::EasingEntry> ways = timeline::easings();
        std::vector<std::string_view> names;
        int current = -1;
        for (const timeline::EasingEntry& way : ways) {
            if (way.easing == key->easing) current = static_cast<int>(names.size());
            names.push_back(way.label);
        }
        p.chips(rect.cutBottom(p.u(32)), names, current, ways_, [this, ways](int i) { setEasing(ways[static_cast<size_t>(i)].easing); });
        rect.cutBottom(p.u(8));
        drawCurve(p, rect, *key);
    }

    void setEasing(const Easing& easing) const {
        change("easing", [&](Animated& v, Micros at) { v.setEasing(at, easing); });
        session().release();
    }

    // The value over the time between two keyframes, on a grid that tells both; and how fast it changes, faintly.
    void drawCurve(Painter& p, const Rect& rect, const timeline::Keyframe& key) {
        const Easing easing = key.easing;
        const timeline::Keyframe* next = value().after(key.at);
        if (next == nullptr) return;
        p.canvas.fill(rect, color::raised, p.u(radius::medium));
        const Rect box{rect.x + p.u(50), rect.y + p.u(6), rect.w - p.u(62), rect.h - p.u(26)};
        const auto placeOf = [&](float x, float y) { return Point{box.x + x * box.w, box.y + (kHighest - y) / (kHighest - kLowest) * box.h}; };
        const auto level = [&](float at, float strength) { p.canvas.line(placeOf(0, at), placeOf(1, at), color::line.withAlpha(strength), p.u(1)); };
        for (int i = -2; i <= 6; i++) level(static_cast<float>(i) / 4, i == 0 || i == 4 ? 1 : 0.4f);
        for (int i = 0; i <= 8; i++) p.canvas.line(placeOf(static_cast<float>(i) / 8, kHighest), placeOf(static_cast<float>(i) / 8, kLowest), color::line.withAlpha(i % 4 == 0 ? 0.9f : 0.4f), p.u(1));

        const PropertyView view(*property_, clip());
        for (const float at : {0.0f, 0.5f, 1.0f}) {
            const std::string shown = view.text(key.value + (next->value - key.value) * at);
            p.label({rect.x + p.u(4), placeOf(0, at).y - p.u(8), p.u(42), p.u(16)}, shown, Font::Small, at == 0.5f ? color::faint : color::muted, Side::Right);
            const Micros time = key.at + static_cast<Micros>(static_cast<double>(next->at - key.at) * at);
            const Side side = at == 0 ? Side::Left : at == 1 ? Side::Right : Side::Center;
            p.label({box.x, box.bottom() + p.u(2), box.w, p.u(16)}, secondsText(time), Font::Small, at == 0.5f ? color::faint : color::muted, side);
        }

        constexpr int kSteps = 64;
        std::array<float, kSteps + 1> values;
        for (int i = 0; i <= kSteps; i++) values[static_cast<size_t>(i)] = easing.at(static_cast<float>(i) / kSteps);
        const auto way = [&values](int i) { return std::fabs(values[static_cast<size_t>(i)] - values[static_cast<size_t>(i - 1)]); };
        float fastest = 0;
        for (int i = 1; i <= kSteps; i++) fastest = std::max(fastest, way(i));
        const auto speedAt = [&](int i) { return Point{box.x + (static_cast<float>(i) - 0.5f) / kSteps * box.w, box.bottom() - way(i) / std::max(fastest, 1e-6f) * box.h * kSpeedPart}; };
        for (int i = 2; i <= kSteps; i++) p.canvas.line(speedAt(i - 1), speedAt(i), color::accent.withAlpha(0.4f), p.u(1.2f));
        for (int i = 1; i <= kSteps; i++) p.canvas.line(placeOf(static_cast<float>(i - 1) / kSteps, values[static_cast<size_t>(i - 1)]), placeOf(static_cast<float>(i) / kSteps, values[static_cast<size_t>(i)]), color::text, p.u(2));
        p.label({box.x, box.y, box.w - p.u(4), p.u(16)}, "Speed", Font::Small, color::accent.withAlpha(0.7f), Side::Right);

        // Where the playhead is.
        const float now = std::clamp(static_cast<float>(local() - key.at) / static_cast<float>(std::max<Micros>(next->at - key.at, 1)), 0.0f, 1.0f);
        const Point dot = placeOf(now, easing.at(now));
        p.canvas.line({dot.x, box.y}, {dot.x, box.bottom()}, color::accent.withAlpha(0.6f), p.u(1));
        p.canvas.fill({dot.x - p.u(5), dot.y - p.u(5), p.u(10), p.u(10)}, color::accent, p.u(5));
        if (easing.kind != Easing::Kind::Curve) return;
        for (const bool first : {true, false}) {
            const Point end = placeOf(first ? 0 : 1, first ? 0 : 1), handle = first ? placeOf(easing.x1, easing.y1) : placeOf(easing.x2, easing.y2);
            p.canvas.line(end, handle, color::key, p.u(1.4f));
            p.canvas.fill({handle.x - p.u(6), handle.y - p.u(6), p.u(12), p.u(12)}, color::key, p.u(6));
            p.onDrag(Rect{handle.x, handle.y, 0, 0}.inset(-p.u(20), -p.u(20)),
                     {.begin = [this, easing](Point) { held_ = easing; },
                      .move = [this, first, box](Point, Point delta) {
                          Easing to = held_;
                          float &x = first ? to.x1 : to.x2, &y = first ? to.y1 : to.y2;
                          x = std::clamp(x + delta.x / box.w, 0.0f, 1.0f);
                          y = std::clamp(y - delta.y / box.h * (kHighest - kLowest), kLowest, kHighest);
                          change("curve", [&](Animated& v, Micros at) { v.setEasing(at, to); });
                      },
                      .end = [this](Point) { session().release(); }});
        }
    }

    const Property* property_ = nullptr;
    Scroll names_, ways_;
    // While a finger moves.
    Micros from_ = 0, moved_ = 0;
    Easing held_;
};

}  // namespace

PanelPtr keyframes(Desk& desk) { return std::make_unique<KeyPanel>(desk); }

}  // namespace kortavo::ui::panels
