#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "ui/canvas.h"
#include "ui/theme.h"
#include "ui/touch_map.h"

namespace kortavo::ui {

// A place that is longer than its window. Whoever shows it keeps this between frames.
struct Scroll {
    float at = 0, velocity = 0;
    float start = 0;  // when the finger came down
};

// The value beside a slider: as it is shown, and how one that was typed is read back into what the slider holds. Without
// a way of its own it is a number, of which "%" is a hundredth.
struct Reading {
    using Read = std::function<std::optional<float>(std::string_view typed)>;

    Reading(std::string text) : text(std::move(text)) {}  // NOLINT: most values are only a text
    Reading(const char* text) : text(text) {}             // NOLINT
    Reading(std::string text, Read read) : text(std::move(text)), read(std::move(read)) {}

    std::optional<float> parse(std::string_view typed) const;

    std::string text;
    Read read;
};
// The number a text begins with, also with a comma, as many languages write it.
std::optional<float> numberIn(std::string_view text);

enum class Side { Left, Center, Right };
enum class ButtonStyle { Accent, Plain, Danger, Bare };  // Bare: nothing behind it

struct SliderRange {
    float from = 0, to = 1;
    float neutral = 0;  // where it sticks a little, and where the filled part begins
};

// How large parts are, for a place with many of them. density.h knows what the user wants.
struct Density {
    float scale = 1;  // of all layout units
    float knob = 16;  // of a slider, in units of full size
    Font body = Font::Body;
};

// Draws the parts all screens are made of and notes in the touch map what they do. Lives for one frame. Rects are in
// pixels; u() turns layout units into pixels.
class Painter {
public:
    using Action = std::function<void()>;

    Painter(Canvas& canvas, TouchMap& touch, const Viewport& view, double seconds, float elapsed) : canvas(canvas), touch(touch), view(view), seconds(seconds), elapsed(elapsed) {}

    Canvas& canvas;
    TouchMap& touch;
    const Viewport& view;
    const double seconds;  // since the program began, for what moves
    const float elapsed;   // since the last frame

    // Asks for a line of text over the screen, beginning with one that is there. Empty where nobody can be asked.
    std::function<void(const std::string& title, const std::string& text, std::function<void(const std::string&)> answer)> ask;

    // Tells something in a line over the screen. Empty where nobody reads it.
    std::function<void(std::string)> say;

    // Brings the keyboard back when the user has put it away. Empty where there is none.
    std::function<void()> type;

    float u(float units) const { return units * view.unit * density_.scale; }
    // The font that takes the place of `wanted` here.
    Font font(Font wanted) const { return wanted == Font::Body ? density_.body : wanted; }

    // Until the returned object goes, parts are as large as `density` says.
    class Dense {
    public:
        Dense(Painter& painter, const Density& density) : painter_(painter), before_(std::exchange(painter.density_, density)) {}
        ~Dense() { painter_.density_ = before_; }
        Dense(const Dense&) = delete;
        Dense& operator=(const Dense&) = delete;

    private:
        Painter& painter_;
        Density before_;
    };
    [[nodiscard]] Dense dense(const Density& density) { return Dense(*this, density); }
    // Something is still moving, so another frame must follow at once.
    void keepMoving() { nextFrame_ = 0; }
    // Something will look different after so many seconds, though nobody touches the screen.
    void lookAgainIn(float seconds) { nextFrame_ = std::min(nextFrame_, seconds); }
    float nextFrame() const { return nextFrame_; }

    // ---------------------------------------------------------------- the pointer of a mouse
    bool hovered(const Rect& rect) const;
    // Answers a pointer over something that can be clicked.
    void answer(const Rect& rect, float radius);
    // What is told beside a pointer that rests there.
    void hint(const Rect& rect, std::string_view text);
    const std::string& hinted() const { return hint_; }

    // Until the returned object goes, nothing is drawn or touched outside of `rect`.
    class Clipped {
    public:
        Clipped(Painter& painter, const Rect& rect);
        ~Clipped();
        Clipped(const Clipped&) = delete;
        Clipped& operator=(const Clipped&) = delete;

    private:
        Painter& painter_;
        std::optional<Rect> before_;
    };
    [[nodiscard]] Clipped clip(const Rect& rect) { return Clipped(*this, rect); }
    bool visible(const Rect& rect) const;

    // ---------------------------------------------------------------- touch, inside of the clip
    void onTap(const Rect& rect, Action action);
    void onTouch(const Rect& rect, std::function<void(Point)> action);
    void onDrag(const Rect& rect, Drag drag, Axis axis = Axis::Any);
    void onHold(const Rect& rect, Drag drag);
    // A place that scrolls by touch: moves `scroll` along and keeps it within `length`, the size of what is inside.
    void scroll(const Rect& rect, Scroll& scroll, float length, Axis axis);

    // ---------------------------------------------------------------- parts
    // One line, in the middle of the height, cut with "…" when it is too long.
    void label(const Rect& rect, std::string_view text, Font font = Font::Body, Color color = color::text, Side side = Side::Left);
    // Many lines, broken at spaces. Returns the height; draws nothing without `draw`.
    float paragraph(const Rect& rect, std::string_view text, Font font, Color color, bool draw = true);
    void icon(const Rect& box, Icon icon, Color color = color::text, float units = size::icon);

    void iconButton(const Rect& rect, Icon icon, Action action, Color color = color::text, bool enabled = true);
    void button(const Rect& rect, std::string_view text, Action action, ButtonStyle style = ButtonStyle::Plain, std::optional<Icon> icon = std::nullopt);
    // Only the icon, for what one knows without words. A finger held on it is told the name.
    void button(const Rect& rect, Icon icon, std::string_view name, Action action, ButtonStyle style = ButtonStyle::Plain);
    // An icon with its name below it.
    void tile(const Rect& rect, Icon icon, std::string_view name, bool on, Action action);
    // A rounded word that is on or off.
    void chip(const Rect& rect, std::string_view text, bool on, Action action);
    float chipWidth(std::string_view text) { return canvas.textWidth(font(Font::Body), text) + u(24); }
    // A row of chips that scrolls sideways. `pick` gets the number of one.
    void chips(const Rect& rect, std::span<const std::string_view> labels, int current, Scroll& scroll, const std::function<void(int)>& pick);
    void toggle(const Rect& rect, std::string_view text, bool on, Action action);
    // An icon with a name that a pointer brings up. `on` is what stays pressed.
    void tool(const Rect& rect, Icon icon, std::string_view name, Action action, bool enabled = true, bool on = false);
    // Label, line and value. `change` gets every new value, `done` comes when the finger leaves. A tap on the value lets one
    // type it.
    void slider(const Rect& rect, std::string_view text, float value, const SliderRange& range, const Reading& shown, std::function<void(float)> change, Action done);

private:
    Rect touchable(const Rect& rect) const;

    // The part of a button that is seen, and its color.
    std::pair<Rect, Color> face(const Rect& rect, ButtonStyle style);

    Density density_;
    std::optional<Rect> clip_;
    float nextFrame_ = 1;
    std::string hint_;
};

// "35%", with a sign when `sign` and it is not 0.
std::string percent(float value, bool sign = false);
// A value as so many percent of `whole`, and back.
Reading partOf(float value, float whole);

}  // namespace kortavo::ui
