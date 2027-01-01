#include "ui/gestures.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace kortavo::ui {
namespace {

constexpr float kSlop = 7;     // units a finger may tremble
constexpr float kClosest = 8;  // pixels between two fingers, below which a ratio means nothing

float distance(Point a, Point b) { return std::max(kClosest, std::hypot(a.x - b.x, a.y - b.y)); }
Point middle(Point a, Point b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2}; }
float direction(Point a, Point b) { return std::atan2(b.y - a.y, b.x - a.x); }

// What two fingers did that were at `a` and `b` and are now at `c` and `d`.
Pinch pinchOf(Point a, Point b, Point c, Point d) {
    constexpr float kPi = std::numbers::pi_v<float>;
    return {middle(a, b), middle(c, d), distance(c, d) / distance(a, b), std::remainder(direction(c, d) - direction(a, b), 2 * kPi) * 180 / kPi};
}

}  // namespace

void Gestures::onPointer(PointerAction action, Point at, uint64_t now, Pointer pointer) {
    const auto finger = find(pointer);
    if (action == PointerAction::Down) {
        if (finger != fingers_.end()) onPointer(PointerAction::Cancel, {}, now, pointer);  // nobody told that it was lifted
        return putDown(pointer, at, now);
    }
    if (finger == fingers_.end()) return;
    if (action == PointerAction::Move) return move(*finger, at, now);
    Finger gone = take(finger);
    if (!gone.own) return;
    if (action == PointerAction::Up) gone.own->up(at, now);
    else gone.own->cancel();
}

std::vector<Gestures::Finger>::iterator Gestures::find(Pointer pointer) {
    return std::find_if(fingers_.begin(), fingers_.end(), [pointer](const Finger& finger) { return finger.pointer == pointer; });
}

void Gestures::putDown(Pointer pointer, Point at, uint64_t now) {
    Finger finger{pointer, at, at, std::nullopt};
    if (!pinches_ && hasRoomAt(at)) {
        finger.own.emplace(map_, at, now, kSlop * unit_);
    } else if (fingers_.size() == 1) {
        // What goes along with others and knows no pinch goes on: the other finger is only a hand that rests there.
        const Point first = fingers_.front().down;
        if (!map_.alongAt(first) || map_.pinchAt(first).move) {
            takeOwn();
            pinches_ = true;
        }
    }
    fingers_.push_back(std::move(finger));
    if (fingers_.size() == 1) return;
    for (Finger& each : fingers_) {
        if (each.own) each.own->onlyDrag();
    }
}

void Gestures::move(Finger& finger, Point at, uint64_t now) {
    const Point before = std::exchange(finger.at, at);
    if (finger.own) return finger.own->move(at, now);
    if (!pinches_ || fingers_.size() != 2) return;
    const Point a = fingers_.front().at, b = fingers_.back().at;
    onPinch(&finger == &fingers_.front() ? pinchOf(before, b, a, b) : pinchOf(a, before, a, b));
}

Gestures::Finger Gestures::take(std::vector<Finger>::iterator finger) {
    Finger gone = std::move(*finger);
    fingers_.erase(finger);
    if (pinches_) onPinchEnd();
    if (fingers_.empty()) pinches_ = false;
    return gone;
}

bool Gestures::hasRoomAt(Point at) const {
    const Drag* const there = map_.alongAt(at);
    return std::all_of(fingers_.begin(), fingers_.end(), [&](const Finger& finger) {
        if (!finger.own) return true;
        const Drag* const held = map_.alongAt(finger.down);
        return there != nullptr && held != nullptr && held != there;
    });
}

void Gestures::takeOwn() {
    for (Finger& finger : fingers_) {
        if (std::optional<OneFinger> own = std::exchange(finger.own, std::nullopt)) own->cancel();
    }
}

void Gestures::letGo() {
    while (!fingers_.empty()) onPointer(PointerAction::Cancel, {}, 0, fingers_.back().pointer);
    onPinchEnd();
}

void Gestures::update(uint64_t now) {
    for (Finger& finger : fingers_) {
        if (finger.own) finger.own->update(now);
    }
}

bool Gestures::isWaiting() const {
    return std::any_of(fingers_.begin(), fingers_.end(), [](const Finger& finger) { return finger.own && finger.own->isWaiting(); });
}

void Gestures::onPinch(const Pinch& pinch) {
    if (!pinch_.move) {
        takeOwn();
        pinch_ = map_.pinchAt(pinch.from);
    }
    if (pinch_.move) pinch_.move(pinch);
}

void Gestures::onWheel(const Wheel& wheel, Point at) {
    if (isActive()) return;  // what is held would lose its place
    if (const auto turn = map_.wheelAt(at, wheel)) turn(wheel);
}

void Gestures::onPinchEnd() {
    const PinchAction pinch = std::exchange(pinch_, {});
    if (pinch.end) pinch.end();
}

}  // namespace kortavo::ui
