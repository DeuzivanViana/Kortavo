#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "base/hsv.h"
#include "ui/color_dropper.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

constexpr int kGradient = 96;  // pixels across: more could not be told apart

uint32_t hexNumber(Color c) { return c.packed() >> 8; }

template <typename ColorOf>
std::shared_ptr<const Pixels> painted(int width, int height, ColorOf colorOf) {
    auto pixels = std::make_shared<Pixels>(Pixels::blank(width, height));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const Color color = colorOf(static_cast<float>(x) / static_cast<float>(std::max(width - 1, 1)), static_cast<float>(y) / static_cast<float>(std::max(height - 1, 1)));
            std::copy_n(std::array{color.r, color.g, color.b, color.a}.data(), 4, pixels->at(x, y));
        }
    }
    return pixels;
}

// Any color: from an area and a strip, by its numbers, or out of the picture. Lies over the panel that asked for it.
class ColorPanel final : public Panel {
public:
    ColorPanel(Desk& desk, Color now, std::function<void(Color)> pick, timeline::ClipId source)
        : Panel(desk), before_(now.withAlpha(1)), now_(before_), hsv_(Hsv::from(now_)), pick_(std::move(pick)), source_(source), clip_(session().selection()), revision_(session().revision()) {}

    std::string_view title() const override { return "Color"; }
    float height() const override { return 350; }
    // What the color belongs to may be gone after any change that was not made here, such as an undo.
    bool stillFits() const override { return session().selection() == clip_ && session().revision() == revision_; }

    render::Inspection inspection() const override {
        return dropper_.isOn() && source_ != timeline::ClipId::None ? render::Inspection{source_, render::Inspection::Kind::Source} : render::Inspection{};
    }
    void drawOver(Painter& p, const Rect& movie) override {
        dropper_.drawOver(p, movie, session(), [this](Color color) { choose(color); });
    }
    bool onKey(Key key) override {
        if (key != Key::Back || !dropper_.isOn()) return false;
        dropper_.stop();
        return true;
    }

    void draw(Painter& p, Rect rect) override {
        drawBar(p, rect.cutTop(p.u(38)));
        rect.cutTop(p.u(8));
        drawKeptColors(p, preferences().get(), rect.cutBottom(p.u(42)), now_, kept_, [this](Color to) { choose(to); });
        drawNumbers(p, rect.cutBottom(p.u(36)));
        rect.cutBottom(p.u(8));
        drawHues(p, rect.cutBottom(p.u(26)));
        rect.cutBottom(p.u(8));
        drawShades(p, rect);
    }

private:
    storage::PreferencesFile& preferences() const { return session().tools().preferences; }

    // `goesOn`: more follows from the same finger, and all of it is one step to undo.
    void set(Hsv hsv, bool goesOn) {
        if (!stillFits()) return;
        hsv_ = hsv;
        now_ = hsv.color();
        give(goesOn);
    }
    void choose(Color color) {
        if (!stillFits()) return;
        now_ = color.withAlpha(1);
        const Hsv hsv = Hsv::from(now_);
        // A grey has no hue: the area stays where it was.
        hsv_ = {hsv.saturation > 0 ? hsv.hue : hsv_.hue, hsv.saturation, hsv.value};
        give(false);
    }
    void give(bool goesOn) {
        if (goesOn) session().inOneStep("color", [this] { pick_(now_); });
        else pick_(now_);
        revision_ = session().revision();
    }

    void drawBar(Painter& p, Rect rect) {
        const Rect swatch = rect.cutLeft(p.u(76)).inset(0, p.u(3));
        p.canvas.fill(swatch, before_, p.u(radius::medium));
        Rect half = swatch;
        p.canvas.fill(half.cutRight(swatch.w * 0.55f), now_, p.u(radius::medium));
        p.canvas.outline(swatch, color::line, p.u(radius::medium), p.u(1));
        p.onTap(swatch, [this] { choose(before_); });
        rect.cutLeft(p.u(8));

        const std::vector<uint32_t>& kept = preferences().get().colors;
        const bool isKept = std::find(kept.begin(), kept.end(), hexNumber(now_)) != kept.end();
        p.iconButton(rect.cutRight(p.u(36)), isKept ? Icon::Delete : Icon::Add, [this, isKept] { keep(!isKept); });
        rect.cutRight(p.u(4));
        p.button(rect.cutRight(p.u(44)), dropper_.isOn() ? Icon::Close : Icon::Pipette, dropper_.isOn() ? "Cancel" : "Take a color from the picture", [this] {
            if (dropper_.isOn()) dropper_.stop();
            else dropper_.start(session());
        }, dropper_.isOn() ? ButtonStyle::Plain : ButtonStyle::Accent);
        rect.cutRight(p.u(8));
        field(p, rect.inset(0, p.u(3)), hexOf(now_), "Color, as #RRGGBB", hexOf(now_), [this](const std::string& text) {
            const std::optional<Color> to = colorFromHex(text);
            if (!to) return session().say("That is no color. Write it as #1A2B3C");
            choose(*to);
        });
    }

    void keep(bool on) const {
        preferences().change([number = hexNumber(now_), on](storage::Preferences& wanted) {
            std::erase(wanted.colors, number);
            if (on) wanted.colors.insert(wanted.colors.begin(), number);
            if (wanted.colors.size() > storage::Preferences::kMostColors) wanted.colors.pop_back();
        });
        session().say(on ? "Kept with the colors, everywhere in the app" : "No longer kept");
    }

    // Something to tap and then to type.
    void field(Painter& p, const Rect& rect, std::string_view shown, std::string_view title, std::string text, std::function<void(const std::string&)> typed) {
        p.canvas.fill(rect, color::raised, p.u(radius::medium));
        p.label(rect, shown, Font::Body, color::text, Side::Center);
        // The dialog may outlive this panel.
        p.onTap(rect, [this, title = std::string(title), text = std::move(text), typed = std::move(typed)] {
            host().ask(Dialog::prompt(title, text, "Set", [life = std::weak_ptr<const int>(life_), typed](const std::string& answer) {
                if (!life.expired()) typed(answer);
            }));
        });
    }

    void drawNumbers(Painter& p, Rect rect) {
        rect = rect.inset(0, p.u(2));
        p.chip(rect.cutLeft(p.u(56)), byLight_ ? "RGB" : "HSV", false, [this] { byLight_ = !byLight_; });
        const std::array<float, 3> values = byLight_ ? std::array<float, 3>{static_cast<float>(now_.r), static_cast<float>(now_.g), static_cast<float>(now_.b)} : std::array{hsv_.hue, hsv_.saturation * 100, hsv_.value * 100};
        const std::array<float, 3> most = byLight_ ? std::array{255.0f, 255.0f, 255.0f} : std::array{360.0f, 100.0f, 100.0f};
        const float gap = p.u(8), width = (rect.w - 3 * gap) / 3;
        for (size_t i = 0; i < 3; i++) {
            rect.cutLeft(gap);
            const std::string number = std::to_string(std::lround(values[i])), name(1, (byLight_ ? "RGB" : "HSV")[i]);
            field(p, rect.cutLeft(width), name + "  " + number, name + ", from 0 to " + std::to_string(std::lround(most[i])), number, [this, i, values, most, byLight = byLight_](const std::string& text) {
                char* end = nullptr;
                const float typed = std::strtof(text.c_str(), &end);
                if (end == text.c_str() || !std::isfinite(typed)) return session().say("That is not a number");
                std::array<float, 3> to = values;
                to[i] = std::clamp(typed, 0.0f, most[i]);
                const auto whole = [&to](size_t which) { return static_cast<uint8_t>(std::lround(to[which])); };
                if (byLight) choose({whole(0), whole(1), whole(2)});
                else set({to[0], to[1] / 100, to[2] / 100}, false);
            });
        }
    }

    // A place where a finger chooses at once and goes on. `at` gets parts of the place, from 0 to 1.
    void follow(Painter& p, const Rect& touch, const Rect& rect, const std::function<Hsv(Hsv, Point)>& at) {
        const auto move = [this, rect, at](Point finger) {
            set(at(hsv_, {std::clamp((finger.x - rect.x) / rect.w, 0.0f, 1.0f), std::clamp((finger.y - rect.y) / rect.h, 0.0f, 1.0f)}), true);
        };
        p.onTouch(touch, [this, move](Point finger) {
            move(finger);
            session().release();
        });
        p.onDrag(touch, {.begin = move, .move = [move](Point finger, Point) { move(finger); }, .end = [this](Point) { session().release(); }});
    }

    void drawKnob(Painter& p, Point at, Color inside) const {
        const Rect knob = Rect{at.x, at.y, 0, 0}.inset(-p.u(10), -p.u(10));
        p.canvas.fill(knob.inset(-p.u(1), -p.u(1)), color::dim, p.u(11));
        p.canvas.fill(knob, color::onPicture, p.u(10));
        p.canvas.fill(knob.inset(p.u(2.5f), p.u(2.5f)), inside, p.u(7.5f));
    }

    void drawHues(Painter& p, const Rect& rect) {
        const Rect strip = rect.inset(p.u(10), p.u(5));
        static const auto hues = painted(180, 8, [](float x, float) { return Hsv{x * 360, 1, 1}.color(); });
        p.canvas.picture(hues, strip, strip.h / 2);
        drawKnob(p, {strip.x + strip.w * hsv_.hue / 360, strip.center().y}, Hsv{hsv_.hue, 1, 1}.color());
        follow(p, rect, strip, [](Hsv hsv, Point at) { return Hsv{at.x * 360, hsv.saturation, hsv.value}; });
    }

    // Stronger to the right, brighter to the top.
    void drawShades(Painter& p, const Rect& rect) {
        if (rect.w < 2 || rect.h < 2) return;
        const int high = std::max(2, static_cast<int>(kGradient * rect.h / rect.w));
        if (!shades_ || shadesOf_ != hsv_.hue || shades_->height != high) {
            shadesOf_ = hsv_.hue;
            shades_ = painted(kGradient, high, [this](float x, float y) { return Hsv{shadesOf_, x, 1 - y}.color(); });
        }
        p.canvas.picture(shades_, rect, p.u(radius::medium));
        const float edge = p.u(6);
        const Rect inside = rect.inset(edge, edge);
        drawKnob(p, {std::clamp(rect.x + rect.w * hsv_.saturation, inside.x, inside.right()), std::clamp(rect.y + rect.h * (1 - hsv_.value), inside.y, inside.bottom())}, now_);
        follow(p, rect, rect, [](Hsv hsv, Point at) { return Hsv{hsv.hue, at.x, 1 - at.y}; });
    }

    const Color before_;
    Color now_;
    Hsv hsv_;  // remembers the hue of what became grey
    std::function<void(Color)> pick_;
    timeline::ClipId source_, clip_;
    uint64_t revision_;
    ColorDropper dropper_;
    Scroll kept_;
    bool byLight_ = true;
    std::shared_ptr<const Pixels> shades_;
    float shadesOf_ = 0;
    std::shared_ptr<const int> life_ = std::make_shared<const int>(0);
};

}  // namespace

PanelPtr color(Desk& desk, Color now, std::function<void(Color)> pick, timeline::ClipId source) { return std::make_unique<ColorPanel>(desk, now, std::move(pick), source); }

}  // namespace kortavo::ui::panels
