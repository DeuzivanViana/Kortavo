#pragma once

#include <deque>

#include "base/progress.h"
#include "ui/facts.h"
#include "ui/job_view.h"

namespace kortavo::ui {

// What any job can tell of itself: what it is doing, how much of it is done, how fast, and how long it still takes.
class JobFacts final : public JobView {
public:
    // Of a job that is there for as long as this is.
    explicit JobFacts(const Progress& progress) : progress_(progress) {}

    float height(const Painter& p) const override;
    void draw(Painter& p, Rect rect) override;

private:
    struct Look {
        double seconds;
        int64_t done;
    };
    double speedOf(const Progress::Stage& stage, double seconds);  // units a second; 0: not known yet

    const Progress& progress_;
    double started_ = -1;  // seconds
    int stage_ = -1;
    std::deque<Look> looks_;  // at the stage, the newest last
};

}  // namespace kortavo::ui
