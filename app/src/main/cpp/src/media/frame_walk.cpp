#include "media/frame_walk.h"

#include <utility>

namespace kortavo::media {
namespace {

constexpr Micros kWorthASeek = kSecond * 3 / 2;  // decoding this far is slower than looking for a sync point

}  // namespace

FramePtr FrameWalk::to(Micros time, std::optional<Clock::time_point> until, bool& there) {
    there = true;
    const Micros upTo = time + kFrameTolerance;
    if (frame_ && frame_->time <= upTo && (ended_ || (following_ && following_->time > upTo))) return frame_;
    const bool goesBack = frame_ && upTo < frame_->time;
    if (goesBack && isFirst_ && time >= begunFor_) return frame_;  // another seek would lead here again
    if (goesBack || isWorthASeek(time)) {
        FramePtr first = near(time);
        if (until) {
            there = first && first->time + kFrameTolerance >= time && first->time <= upTo;
            return first;
        }
        if (!first) return nullptr;
    }

    // Goes through the pictures up to `time` and shows only the last of them; the one after it is kept for the next call.
    std::optional<PictureDecoder::Picture> last;
    while (!following_ || following_->time <= upTo) {
        if (following_) {
            if (last) decoder_.drop(*last);
            last = std::exchange(following_, std::nullopt);
            if (until && Clock::now() > *until) {
                there = false;
                return show(*last, false);
            }
        }
        const std::optional<PictureDecoder::Picture> next = decoder_.next();
        if (!next) {
            // The last picture would stand still for as long as the movie plays.
            if (decoder_.failed()) return nullptr;
            ended_ = true;
            break;
        }
        position_ = next->time;
        following_ = next;
    }
    // Before the first frame, that one is shown.
    const bool isFirst = !last && !frame_ && following_;
    if (isFirst) last = std::exchange(following_, std::nullopt);
    return last ? show(*last, isFirst) : frame_;
}

FramePtr FrameWalk::near(Micros time) {
    if (frame_ && time + kFrameTolerance >= frame_->time && time <= position_ + kWorthASeek) {
        bool there = false;
        return to(time, std::nullopt, there);
    }
    seek(time);
    const std::optional<PictureDecoder::Picture> first = decoder_.next();
    if (!first) return nullptr;
    position_ = first->time;
    return show(*first, true);
}

FramePtr FrameWalk::after() {
    if (!frame_ || ended_) return nullptr;
    if (!following_) following_ = decoder_.next();
    if (!following_) {
        ended_ = !decoder_.failed();
        return nullptr;
    }
    position_ = following_->time;
    return show(*std::exchange(following_, std::nullopt), false);
}

// Without a sync point in between it would go back, and a decoder that cannot keep up with a long way between two of them
// would show the first one again and again.
bool FrameWalk::isWorthASeek(Micros time) { return time > position_ + kWorthASeek && decoder_.syncBefore(time) > position_; }

void FrameWalk::seek(Micros time) {
    following_.reset();
    ended_ = false;
    frame_.reset();
    decoder_.seek(time);
    position_ = begunFor_ = time;
}

FramePtr FrameWalk::show(const PictureDecoder::Picture& picture, bool isFirst) {
    FramePtr shown = decoder_.show(picture);
    if (shown) frame_ = shown;
    isFirst_ = isFirst;
    return shown;
}

}  // namespace kortavo::media
