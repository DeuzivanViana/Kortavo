#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "ui/one_finger.h"
#include "ui/touch_map.h"

namespace kortavo::ui {

// Decides what the fingers on the screen do together, and lets each that has something of its own do that. Two fingers pinch,
// unless each holds an area whose drag goes along with others (Drag::goesAlong): then both drag, and more may join them.
class Gestures {
public:
    explicit Gestures(const TouchMap& map) : map_(map) {}

    void setUnit(float unit) { unit_ = unit; }
    void onPointer(PointerAction action, Point at, uint64_t now, Pointer pointer = Pointer::Mouse);
    void onPinch(const Pinch& pinch);
    void onPinchEnd();
    void onWheel(const Wheel& wheel, Point at);
    // All fingers are gone, and nobody told.
    void letGo();
    // For holding still, which sends no event.
    void update(uint64_t now);
    bool isWaiting() const;

    // While a finger is down its handlers may still be called, so what they point at must stay.
    bool isActive() const { return !fingers_.empty() || pinch_.move; }

private:
    struct Finger {
        Pointer pointer;
        Point down, at;
        std::optional<OneFinger> own;  // nothing: it pinches, or came down where it would only disturb the others
    };

    std::vector<Finger>::iterator find(Pointer pointer);
    void putDown(Pointer pointer, Point at, uint64_t now);
    void move(Finger& finger, Point at, uint64_t now);
    // It is none of the fingers any more.
    Finger take(std::vector<Finger>::iterator finger);
    // Whether one more finger there would have something of its own.
    bool hasRoomAt(Point at) const;
    void takeOwn();  // from all fingers

    const TouchMap& map_;
    float unit_ = 1;
    std::vector<Finger> fingers_;  // in the order in which they came down
    bool pinches_ = false;  // from the second finger until all are up: what is left of a pinch is no drag
    PinchAction pinch_;
};

}  // namespace kortavo::ui
