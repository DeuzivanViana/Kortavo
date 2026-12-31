#include "media/frame_pairs.h"

#include <algorithm>

namespace kortavo::media {

bool FramePairs::holds(Micros time, bool both) const {
    if (!held_.before || time + kFrameTolerance < std::min(held_.before->time, askedFor_)) return false;
    return held_.after ? time + kFrameTolerance < held_.after->time : both && isLast_;
}

FramePair FramePairs::at(Micros time, bool both, std::optional<std::chrono::milliseconds> patience, bool& there) {
    there = true;
    if (holds(time, both)) return held_;
    held_ = {patience ? reader_->frameBy(time, *patience, there) : reader_->frameAt(time), nullptr};
    askedFor_ = time;
    isLast_ = false;
    if (held_.before && both && there) {
        held_.after = reader_->frameAfter();
        isLast_ = !held_.after;
    }
    return held_;
}

FramePtr FramePairs::near(Micros time) {
    held_ = {};
    return reader_->frameNear(time);
}

}  // namespace kortavo::media
