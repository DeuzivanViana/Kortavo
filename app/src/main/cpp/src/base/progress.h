#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

namespace kortavo {

// Shared by a worker, which reports here, and the screen, which reads it with every frame and may cancel.
class Progress {
public:
    enum class Unit { None, Bytes, Micros, Frames };
    // What the worker is at, for who wants to know more than how much is done.
    struct Stage {
        std::string name;
        int64_t done = 0, total = 0;
        Unit unit = Unit::None;
        int number = 0;  // a new one with each stage, so what was measured in the last one can be forgotten
    };

    void report(double fraction) { fraction_.store(static_cast<float>(from_ + (to_ - from_) * fraction), std::memory_order_relaxed); }
    // The same in things that can be counted. The total may be unknown, 0: then only what is done is told.
    void count(int64_t done, int64_t total, Unit unit) {
        if (total > 0) report(static_cast<double>(done) / static_cast<double>(total));
        const std::lock_guard lock(mutex_);
        stage_.done = done;
        stage_.total = total;
        stage_.unit = unit;
    }
    float fraction() const { return fraction_.load(std::memory_order_relaxed); }
    // For the worker, when its work has parts that each report from 0 to 1: the next one goes between these two.
    void beginPart(double from, double to, std::string name = {}) {
        from_ = from;
        to_ = to;
        if (!name.empty()) enter(std::move(name));
    }
    // Says what comes now, without a part of its own.
    void enter(std::string name) {
        const std::lock_guard lock(mutex_);
        stage_ = {std::move(name), 0, 0, Unit::None, stage_.number + 1};
    }
    Stage stage() const {
        const std::lock_guard lock(mutex_);
        return stage_;
    }

    void cancel() {
        cancelled_.store(true, std::memory_order_relaxed);
        hold(false);
    }
    bool cancelled() const { return cancelled_.load(std::memory_order_relaxed); }

    // Work that is in the way for a moment stands still while it is held.
    void hold(bool held) {
        held_.store(held);
        held_.notify_all();
    }
    // For the worker, between two pieces of its work.
    void waitWhileHeld() const { held_.wait(true); }

private:
    std::atomic<float> fraction_{0};
    std::atomic<bool> cancelled_{false}, held_{false};
    double from_ = 0, to_ = 1;
    mutable std::mutex mutex_;  // of the stage
    Stage stage_;
};

}  // namespace kortavo
