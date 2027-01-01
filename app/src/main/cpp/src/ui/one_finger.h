#pragma once

#include <cstdint>
#include <deque>

#include "ui/touch_map.h"

namespace kortavo::ui {

// One finger from when it comes down until it is gone: tells a tap, a drag and a hold apart, and calls what the touch map
// has for them where it came down.
class OneFinger {
public:
    // `slop`: the pixels it may tremble.
    OneFinger(const TouchMap& map, Point at, uint64_t now, float slop);

    void move(Point at, uint64_t now);
    void up(Point at, uint64_t now);
    // Others are there too: then it taps and holds nothing.
    void onlyDrag();
    // It means nothing any more: what it drags ends where it is, and it taps nothing.
    void cancel() { finish({}); }
    // For holding still, which sends no event.
    void update(uint64_t now);
    bool isWaiting() const { return state_ == State::Pressed && hold_.begin; }

private:
    enum class State { Pressed, Dragging, Ignored };
    struct Sample {
        Point at;
        uint64_t time;
    };

    void startDrag(Drag drag, Point at);
    void finish(Point velocity);
    Point velocity(uint64_t now) const;

    const TouchMap* map_;
    float slop_;
    State state_ = State::Pressed;
    Point down_, last_;
    uint64_t downAt_;
    std::function<void(Point)> tap_;
    Drag drag_, hold_;
    std::deque<Sample> samples_;  // of the last moments, for the speed at the end
};

}  // namespace kortavo::ui
