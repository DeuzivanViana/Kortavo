#pragma once

#include <span>
#include <string_view>

namespace kortavo::timeline {

// How a value travels from one keyframe to the next. A curve goes from (0, 0) to (1, 1) with two handles, like
// cubic-bezier() in CSS: across is the time, up is the way that is done. A handle over 1 or under 0 overshoots.
struct Easing {
    // Glide goes on into the next way without stopping, as long as that one glides too: Animated knows its neighbours.
    enum class Kind { Curve, Hold, Bounce, Elastic, Glide };

    Kind kind = Kind::Curve;
    float x1 = 0.4f, y1 = 0, x2 = 0.6f, y2 = 1;

    // The part of the way that is done after a part `t` of the time. Of a Glide as if it were alone.
    float at(float t) const;
    // Of a curve, what is left of it from a part `t` of the time on, and what comes before; any other kind stays as it is.
    Easing from(float t) const;
    Easing until(float t) const;
    bool operator==(const Easing&) const = default;
};

struct EasingEntry {
    std::string_view id, label;
    Easing easing;
};
std::span<const EasingEntry> easings();
// By its id; the first entry when there is none.
Easing easingNamed(std::string_view id);

}  // namespace kortavo::timeline
