#pragma once

#include <algorithm>
#include <cstdint>

namespace kortavo::ui {

// Keeps the preview fluent on every phone: how sharp the picture is while it plays follows how fast the last frames
// came. It gets coarser soon and finer slowly, so that it does not swing between the two.
class FramePace {
public:
    static constexpr float kCoarsest = 0.4f;

    // `elapsed`: seconds since the frame before.
    void note(float elapsed) {
        if (elapsed <= 0 || elapsed > 0.5f) return;  // it did not play in between
        average_ += (elapsed - average_) * 0.1f;
        wait_ = std::max(wait_ - elapsed, 0.0f);
        if (wait_ > 0) return;
        if (average_ > kSlow && detail_ > kCoarsest) change(detail_ * 0.8f, 0.5f);
        else if (average_ < kFast && detail_ < 1) change(detail_ * 1.15f, 3);
    }
    float detail() const { return detail_; }  // a part of the full number of rows

private:
    static constexpr float kSlow = 1.0f / 26, kFast = 1.0f / 40;

    void change(float detail, float wait) {
        detail_ = std::clamp(detail, kCoarsest, 1.0f);
        wait_ = wait;
        average_ = 1.0f / 30;
    }

    float average_ = 1.0f / 30, detail_ = 1, wait_ = 0.5f;
};

// Spares the battery of a phone with a fast screen: no more than 60 frames a second. Times are in nanoseconds.
class FrameLimit {
public:
    static constexpr uint64_t kFrame = 1'000'000'000 / 60;

    // How long to wait before the next frame begins; the caller waits that long.
    uint64_t waitFrom(uint64_t now) {
        const uint64_t due = last_ + kFrame;
        // On a screen of 60 the screen itself keeps the time, and waiting for the rest would miss its turn.
        if (last_ == 0 || now + kNearly >= due) {
            last_ = now;
            return 0;
        }
        last_ = due;
        return due - now;
    }

private:
    static constexpr uint64_t kNearly = 1'500'000;

    uint64_t last_ = 0;
};

}  // namespace kortavo::ui
