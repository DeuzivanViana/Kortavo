#pragma once

#include <memory>
#include <mutex>

#include "base/pixels.h"

namespace kortavo::engine {

// What an export has got to: the worker writes it down, the screen reads it.
class ExportWatch {
public:
    struct State {
        int64_t frame = 0, frames = 0;          // done, and all there are
        std::shared_ptr<const Pixels> picture;  // a small one of the frame drawn a moment ago; may be missing
    };

    void begin(int64_t frames) {
        const std::lock_guard lock(mutex_);
        state_ = {0, frames, nullptr};
    }
    void drew(int64_t frame, std::shared_ptr<const Pixels> picture) {
        const std::lock_guard lock(mutex_);
        state_.frame = frame;
        if (picture) state_.picture = std::move(picture);
    }
    State state() const {
        const std::lock_guard lock(mutex_);
        return state_;
    }

private:
    mutable std::mutex mutex_;
    State state_;
};

}  // namespace kortavo::engine
