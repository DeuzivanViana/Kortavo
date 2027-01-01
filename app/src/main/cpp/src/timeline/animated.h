#pragma once

#include <vector>

#include "base/time.h"
#include "timeline/easing.h"

namespace kortavo::timeline {

// How a value goes through a keyframe, whatever its speed: straight to it and straight on; round, as its neighbours ask for;
// or bent by the two handles of a cubic curve, which are `in` and `out` away from the value of the keyframe.
struct Bend {
    enum class Turn { Sharp, Round, Free };

    Turn turn = Turn::Sharp;
    float in = 0, out = 0;  // only of a free one

    bool operator==(const Bend&) const = default;
};

struct Keyframe {
    Micros at = 0;  // from the start of the clip
    float value = 0;
    Easing easing;  // of the way to the next one
    Bend bend{};

    bool operator==(const Keyframe&) const = default;
};

// A property of a clip, such as its opacity: one value, or keyframes it moves through.
class Animated {
public:
    Animated(float value = 0) : base_(value) {}  // NOLINT: a plain number is an Animated that stands still

    float at(Micros time) const;
    bool isAnimated() const { return !keys_.empty(); }
    float base() const { return base_; }
    const std::vector<Keyframe>& keys() const { return keys_; }

    // What the user does when moving a slider: changes the value, or the keyframe at `time` when there are any.
    void set(Micros time, float value);
    void addKey(Keyframe key);
    // One with the value there is now, which goes on the way those around it do.
    void addKeyAt(Micros time);
    // The keyframe near `time`; gone with the last one, the value stays where it was.
    void removeKey(Micros time);
    const Keyframe* keyAt(Micros time) const;
    void clearKeys(Micros time);
    // To another time, but not over its neighbours. Returns where it is then.
    Micros moveKey(Micros from, Micros to);
    // The keyframe whose way to the next one goes on at `time`; null when nothing moves there.
    const Keyframe* segmentAt(Micros time) const;
    void setEasing(Micros time, const Easing& easing);  // of that way
    void setEasings(const Easing& easing);               // of every way, and of those to come behind the last keyframe
    // As a curve that stands alone: how a Glide really goes there, between its neighbours.
    Easing easingAt(Micros time) const;
    // At the keyframe near `time`. bendAt() tells the handles of every kind, and nothing where there is no keyframe.
    void setBend(Micros time, const Bend& bend);
    Bend bendAt(Micros time) const;
    // The nearest keyframe before or after `time`, not the one at `time`.
    const Keyframe* before(Micros time) const;
    const Keyframe* after(Micros time) const;

    // For cuts: the part from `time` on, and the part before it. The value at the cut stays the same on both sides.
    Animated from(Micros time) const;
    Animated until(Micros time) const;
    // For speed changes: each keyframe to where `moved` says, which must keep their order.
    template <typename Moved>
    void retime(const Moved& moved) {
        for (Keyframe& key : keys_) key.at = moved(key.at);
    }
    // For all of its values at once: the largest there is, and every one times `factor`.
    float highest() const;
    void scale(float factor);

    bool operator==(const Animated&) const = default;

private:
    Keyframe joining(Micros time, float value) const;  // a new one that goes on as those around it
    float passSpeed(size_t i) const;                   // in a keyframe of a straight Glide
    Easing easingOf(size_t i) const;                   // from keyframe `i` to the next
    float handleIn(size_t i) const;                    // as Bend has them
    float handleOut(size_t i) const;
    bool isBent(size_t i) const { return keys_[i].bend.turn != Bend::Turn::Sharp || keys_[i + 1].bend.turn != Bend::Turn::Sharp; }
    // The same movement without anything that depends on neighbours, which a cut takes away.
    Animated fixed() const;

    float base_;
    std::vector<Keyframe> keys_;  // by time
};

// Two keyframes closer than this are the same one to a finger.
constexpr Micros kKeyframeReach = kSecond / 20;

}  // namespace kortavo::timeline
