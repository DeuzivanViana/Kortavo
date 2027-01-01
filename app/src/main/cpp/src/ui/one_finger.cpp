#include "ui/one_finger.h"

#include <cmath>
#include <utility>

namespace kortavo::ui {
namespace {

constexpr uint64_t kHoldMs = 320, kSpeedMs = 90;

}  // namespace

OneFinger::OneFinger(const TouchMap& map, Point at, uint64_t now, float slop)
    : map_(&map), slop_(slop), down_(at), last_(at), downAt_(now), tap_(map.tapAt(at)), hold_(map.holdAt(at)), samples_{{at, now}} {}

void OneFinger::move(Point at, uint64_t now) {
    if (state_ == State::Ignored) return;
    last_ = at;
    samples_.push_back({at, now});
    while (samples_.size() > 2 && now - samples_.front().time > kSpeedMs) samples_.pop_front();
    const Point delta{at.x - down_.x, at.y - down_.y};
    if (state_ == State::Pressed) {
        if (std::hypot(delta.x, delta.y) < slop_) return;
        startDrag(map_->dragAt(down_, std::abs(delta.x) > std::abs(delta.y) ? Axis::Across : Axis::Down), down_);
    }
    if (drag_.move) drag_.move(at, delta);
}

void OneFinger::up(Point at, uint64_t now) {
    const bool tapped = state_ == State::Pressed;
    const auto tap = std::move(tap_);
    finish(velocity(now));
    if (tapped && tap) tap(at);
}

void OneFinger::onlyDrag() {
    tap_ = nullptr;
    hold_ = {};
}

void OneFinger::update(uint64_t now) {
    if (isWaiting() && now - downAt_ >= kHoldMs) startDrag(std::exchange(hold_, {}), last_);
}

void OneFinger::startDrag(Drag drag, Point at) {
    drag_ = std::move(drag);
    hold_ = {};
    state_ = drag_.begin || drag_.move || drag_.end ? State::Dragging : State::Ignored;
    if (drag_.begin) drag_.begin(at);
}

void OneFinger::finish(Point velocity) {
    const Drag drag = std::exchange(drag_, {});
    hold_ = {};
    if (std::exchange(state_, State::Ignored) == State::Dragging && drag.end) drag.end(velocity);
}

Point OneFinger::velocity(uint64_t now) const {
    if (samples_.size() < 2 || now - samples_.back().time > kSpeedMs) return {};
    const Sample &from = samples_.front(), &to = samples_.back();
    const float seconds = static_cast<float>(to.time - from.time) / 1000.0f;
    return seconds < 0.005f ? Point{} : Point{(to.at.x - from.at.x) / seconds, (to.at.y - from.at.y) / seconds};
}

}  // namespace kortavo::ui
