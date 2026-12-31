#include <array>

#include "edit/keying.h"
#include "ui/color_dropper.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::KeyMethod;

// The green screen, step by step: which colors go, what is made of the matte, and the light of the wall on what stays.
class ChromaPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Green screen"; }
    float height() const override { return key().on ? 372 : 262; }

    render::Inspection inspection() const override {
        using Kind = render::Inspection::Kind;
        if (dropper_.isOn()) return {clip().id, Kind::Source};
        return {clip().id, !key().on ? Kind::None : view_ == View::Matte ? Kind::Matte : view_ == View::Source ? Kind::Source : Kind::None};
    }
    void drawOver(Painter& p, const Rect& movie) override {
        dropper_.drawOver(p, movie, session(), [this](Color color) { set(place_, color); });
    }
    void onCovered() override { dropper_.stop(); }
    bool onKey(Key key) override {
        if (key != Key::Back || !dropper_.isOn()) return false;
        dropper_.stop();
        return true;
    }

    void draw(Painter& p, Rect rect) override {
        toggle(p, rect.cutTop(p.u(Column::kRow)), "Remove a color", key().on, [](Clip& c) { c.look.chroma.on = !c.look.chroma.on; });
        if (!key().on) return drawStart(p, rect);
        place_ = std::min(place_, edit::keyColorCount(key()));  // undo may have taken some away
        static constexpr std::array<std::string_view, 3> kViews{"Result", "Matte", "Original"};  // as View
        p.chips(rect.cutTop(p.u(32)), kViews, static_cast<int>(view_), views_, [this](int i) { view_ = static_cast<View>(i); });
        rect.cutTop(p.u(6));
        drawColorsThatGo(p, rect.cutTop(p.u(46)));
        rect.cutTop(p.u(4));
        static constexpr std::array<std::string_view, 3> kTabs{"Key", "Edges", "Spill"};
        p.chips(rect.cutTop(p.u(32)), kTabs, tab_, tabs_, [this](int i) {
            tab_ = i;
            scroll_ = {};
        });
        rect.cutTop(p.u(6));
        Column rows(p, rect, scroll_, length_);
        const auto numbers = [&](std::initializer_list<std::string_view> ids) {
            for (const std::string_view id : ids) animate(p, rows, id);
        };
        if (tab_ == 1) return numbers({"key-black", "key-white", "key-shrink", "key-feather"});
        if (tab_ == 2) return numbers({"key-spill", "key-keep"});
        numbers({"key-reach", "key-soft", "key-light"});
        static constexpr std::array<std::string_view, 2> kMethods{"By hue, for screens", "Exact color"};  // as timeline::KeyMethod
        p.chips(rows.row(34), kMethods, static_cast<int>(key().method), methods_, [this](int i) { apply([i](Clip& c) { edit::setKeyMethod(c.look.chroma, static_cast<KeyMethod>(i)); }); });
    }

private:
    enum class View { Result, Matte, Source };

    const edit::Key& key() const { return clip().look.chroma; }

    void set(size_t place, Color color) {
        apply([place, color](Clip& c) {
            c.look.chroma.on = true;
            edit::setKeyColor(c.look.chroma, place, color);
        });
        place_ = std::min(place, edit::keyColorCount(key()) - 1);
    }
    // `place` may be the one after the last, for one more.
    void takeFromPicture(size_t place) {
        place_ = place;
        dropper_.start(session());
    }

    void drawStart(Painter& p, Rect rect) {
        if (dropper_.isOn()) p.button(rect.cutTop(p.u(44)), "Cancel", [this] { dropper_.stop(); });
        else p.button(rect.cutTop(p.u(44)), "Take it from the picture", [this] { takeFromPicture(0); }, ButtonStyle::Accent, Icon::Pipette);
        rect.cutTop(p.u(10));
        p.paragraph(rect, "Touch the wall behind the subject, green, blue or any other, and it becomes see-through. An even light on it helps.", Font::Small, color::muted);
    }

    void drawColorsThatGo(Painter& p, Rect rect) {
        const size_t count = edit::keyColorCount(key());
        if (dropper_.isOn()) {
            p.button(rect.cutLeft(p.u(108)).inset(0, p.u(4)), "Cancel", [this] {
                dropper_.stop();
                place_ = 0;
            });
        } else {
            p.button(rect.cutLeft(p.u(108)).inset(0, p.u(4)), "Pipette", [this] { takeFromPicture(place_); }, ButtonStyle::Accent, Icon::Pipette);
        }
        rect.cutLeft(p.u(8));
        const float dot = p.u(28), step = p.u(37);
        for (size_t i = 0; i < count; i++) {
            const Rect place = rect.cutLeft(step);
            const Rect circle = place.centered(dot);
            p.canvas.fill(circle, edit::keyColor(key(), i), dot / 2);
            const bool on = i == place_;
            p.canvas.outline(on ? circle.inset(-p.u(3), -p.u(3)) : circle, on ? color::bright : color::line, dot / 2 + (on ? p.u(3) : 0), p.u(on ? 2 : 1));
            p.onTap(place, [this, i] { place_ = i; });
        }
        // Any other, by its numbers.
        const size_t chosen = std::min(place_, count - 1);
        const Rect wheel = rect.cutLeft(step);
        drawWheel(p, wheel.centered(dot), edit::keyColor(key(), chosen), false);
        p.onTap(wheel, [this, chosen] {
            place_ = chosen;
            desk_.open(color(desk_, edit::keyColor(key(), chosen), [this, chosen](Color to) { set(chosen, to); }, clip().id));
        });
        if (count < timeline::kMostKeyColors) p.iconButton(rect.cutLeft(p.u(34)), Icon::Add, [this, count] { takeFromPicture(count); }, color::text, !dropper_.isOn());
        if (count > 1) {
            p.iconButton(rect.cutLeft(p.u(34)), Icon::Delete, [this, chosen] {
                apply([chosen](Clip& c) { edit::removeKeyColor(c.look.chroma, chosen); });
                place_ = 0;
            }, color::text, !dropper_.isOn());
        }
    }

    ColorDropper dropper_;
    size_t place_ = 0;  // the color being worked on
    View view_ = View::Result;
    int tab_ = 0;
    Scroll views_, tabs_, methods_, scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr chromaKey(Desk& desk) { return std::make_unique<ChromaPanel>(desk); }

}  // namespace kortavo::ui::panels
