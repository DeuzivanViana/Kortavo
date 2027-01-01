#include "ui/touch_map.h"

#include <algorithm>
#include <cmath>

namespace kortavo::ui {
namespace {

template <typename Areas, typename Accepts>
auto frontMost(const Areas& areas, Point at, Accepts accepts) -> decltype(&areas[0]) {
    const auto hit = std::find_if(areas.rbegin(), areas.rend(), [&](const auto& area) { return area.rect.contains(at) && accepts(area); });
    return hit == areas.rend() ? nullptr : &*hit;
}

constexpr auto kAny = [](const auto&) { return true; };

}  // namespace

std::function<void(Point)> TouchMap::inPart(std::function<void(Point)> act) const {
    if (!first_) return act;
    return [first = first_, act = std::move(act)](Point at) {
        first();
        if (act) act(at);
    };
}

Drag TouchMap::inPart(Drag drag) const {
    if (first_) drag.begin = inPart(std::move(drag.begin));
    return drag;
}

void TouchMap::onMenu(const Rect& rect, std::function<void(Point)> open) { drawing_.menus.push_back({rect, inPart(std::move(open))}); }

std::function<void(Point)> TouchMap::menuAt(Point at) const {
    const auto* area = frontMost(shown_.menus, at, kAny);
    return area == nullptr ? nullptr : area->what;
}

void TouchMap::onTap(const Rect& rect, Action tap) {
    onTouch(rect, [tap = std::move(tap)](Point) {
        if (tap) tap();
    });
}
void TouchMap::onTouch(const Rect& rect, std::function<void(Point)> touch) { drawing_.taps.push_back({rect, inPart(std::move(touch))}); }
void TouchMap::onDrag(const Rect& rect, Drag drag, Axis axis) { drawing_.drags.push_back({rect, inPart(std::move(drag)), axis}); }
void TouchMap::onHold(const Rect& rect, Drag drag) { drawing_.holds.push_back({rect, inPart(std::move(drag))}); }
void TouchMap::onPinch(const Rect& rect, PinchAction pinch) { drawing_.pinches.push_back({rect, std::move(pinch)}); }

std::function<void(Point)> TouchMap::tapAt(Point at) const {
    const auto* area = frontMost(shown_.taps, at, kAny);
    return area == nullptr ? nullptr : area->what;
}

Drag TouchMap::dragAt(Point at, Axis axis) const {
    const auto* area = frontMost(shown_.drags, at, [axis](const DragArea& a) { return a.axis == Axis::Any || a.axis == axis; });
    return area == nullptr ? Drag{} : area->drag;
}

const Drag* TouchMap::alongAt(Point at) const {
    const auto* area = frontMost(shown_.drags, at, kAny);
    return area == nullptr || !area->drag.goesAlong ? nullptr : &area->drag;
}

Drag TouchMap::holdAt(Point at) const {
    const auto* area = frontMost(shown_.holds, at, kAny);
    return area == nullptr ? Drag{} : area->what;
}

void TouchMap::onWheel(const Rect& rect, Axis axis, std::function<void(const Wheel&)> turn) { drawing_.wheels.push_back({rect, axis, std::move(turn)}); }

std::function<void(const Wheel&)> TouchMap::wheelAt(Point at, const Wheel& wheel) const {
    const Axis along = std::abs(wheel.across) > std::abs(wheel.down) ? Axis::Across : Axis::Down;
    const WheelArea* area = frontMost(shown_.wheels, at, [along](const WheelArea& a) { return a.axis == Axis::Any || a.axis == along; });
    if (area == nullptr) area = frontMost(shown_.wheels, at, kAny);
    return area == nullptr ? nullptr : area->turn;
}

PinchAction TouchMap::pinchAt(Point at) const {
    const auto* area = frontMost(shown_.pinches, at, kAny);
    return area == nullptr ? PinchAction{} : area->what;
}

}  // namespace kortavo::ui
