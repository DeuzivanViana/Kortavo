#pragma once

#include <functional>
#include <utility>
#include <vector>

#include "ui/input.h"

namespace kortavo::ui {

enum class Axis { Any, Across, Down };

// What a finger that moves does. Any of them may be missing.
struct Drag {
    std::function<void(Point at)> begin;
    std::function<void(Point at, Point delta)> move;  // delta: since the finger came down
    std::function<void(Point velocity)> end;  // in pixels per second
    // Other fingers may drag other such areas meanwhile. Without it, a second finger on the screen ends the drag.
    bool goesAlong = false;
};

// What two fingers do.
struct PinchAction {
    std::function<void(const Pinch& pinch)> move;
    std::function<void()> end;
};

// What can be touched, noted while a frame is drawn. A gesture is matched with the last whole frame, the front-most
// area first, and keeps the handlers it began with even when the next frames look different.
class TouchMap {
public:
    using Action = std::function<void()>;

    void beginFrame() { drawing_ = {}; }
    void endFrame() { shown_ = std::move(drawing_); }

    void onTap(const Rect& rect, Action tap);
    // Tap with the place that was touched.
    void onTouch(const Rect& rect, std::function<void(Point)> touch);
    void onDrag(const Rect& rect, Drag drag, Axis axis = Axis::Any);
    // A drag that begins by holding still.
    void onHold(const Rect& rect, Drag drag);
    void onPinch(const Rect& rect, PinchAction pinch);
    // Axis::Any takes every turn of the wheel, the others only those along it, unless there is nothing else.
    void onWheel(const Rect& rect, Axis axis, std::function<void(const Wheel&)> turn);
    // A click with the other button of a mouse.
    void onMenu(const Rect& rect, std::function<void(Point)> open);
    // Hides everything noted so far, for a dialog on top of it.
    void cover() { drawing_ = {}; }

    // Each is empty when nothing was there.
    std::function<void(Point)> tapAt(Point at) const;
    Drag dragAt(Point at, Axis axis) const;
    Drag holdAt(Point at) const;
    // The drag there when it goes along with others (Drag::goesAlong), for comparing it with theirs; null when it does not.
    const Drag* alongAt(Point at) const;
    PinchAction pinchAt(Point at) const;
    std::function<void(Point)> menuAt(Point at) const;
    std::function<void(const Wheel&)> wheelAt(Point at, const Wheel& wheel) const;

    // Until the returned object goes, whatever is touched in what is noted calls `first` before anything else. So a part of the
    // screen knows that it is used.
    class Part {
    public:
        Part(TouchMap& map, Action first) : map_(map), before_(std::exchange(map.first_, std::move(first))) {}
        ~Part() { map_.first_ = std::move(before_); }
        Part(const Part&) = delete;
        Part& operator=(const Part&) = delete;

    private:
        TouchMap& map_;
        Action before_;
    };
    [[nodiscard]] Part part(Action first) { return Part(*this, std::move(first)); }

private:
    struct DragArea {
        Rect rect;
        Drag drag;
        Axis axis;
    };
    struct WheelArea {
        Rect rect;
        Axis axis;
        std::function<void(const Wheel&)> turn;
    };
    template <typename What>
    struct Area {
        Rect rect;
        What what;
    };
    struct Frame {
        std::vector<Area<std::function<void(Point)>>> taps;
        std::vector<DragArea> drags;
        std::vector<Area<Drag>> holds;
        std::vector<Area<PinchAction>> pinches;
        std::vector<WheelArea> wheels;
        std::vector<Area<std::function<void(Point)>>> menus;
    };
    // With what comes first in this part of the screen.
    std::function<void(Point)> inPart(std::function<void(Point)> act) const;
    Drag inPart(Drag drag) const;

    Frame drawing_, shown_;
    Action first_;  // of the part that is drawn now
};

}  // namespace kortavo::ui
