#include "edit/together.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::Bend;
using timeline::Easing;
using timeline::Keyframe;

constexpr float kUnchanged = 0.00001f;

// Gives a number keyframes at all those moments, which change nothing of a number that stood still.
void joinIn(Animated& number, const std::vector<Micros>& times) {
    if (number.isAnimated()) return;
    const float still = number.base();
    for (const Micros at : times) number.addKey({at, still, {}, {}});
}

}  // namespace

Numbers poseOf(timeline::Clip& clip) {
    if (auto* c = clip.as<timeline::CameraContent>()) return {&c->x, &c->y, &c->depth, &c->z, &c->orbitX, &c->orbitY, &c->lookX, &c->lookY, &c->roll, &c->lens};
    timeline::Transform& t = clip.look.transform;
    return {&t.x, &t.y, &t.z, &t.rotation, &t.tiltX, &t.tiltY, &t.scale, &t.stretchX, &t.stretchY, &t.slantX, &t.slantY};
}

Numbers placeOf(timeline::Clip& clip) {
    if (auto* c = clip.as<timeline::CameraContent>()) return {&c->x, &c->y, &c->depth};
    timeline::Transform& t = clip.look.transform;
    return {&t.x, &t.y, &t.z};
}

Numbers bendingOf(timeline::Clip& clip) {
    if (auto* c = clip.as<timeline::CameraContent>()) return {&c->x, &c->y, &c->depth, &c->z, &c->orbitX, &c->orbitY, &c->lookX, &c->lookY, &c->roll};
    timeline::Transform& t = clip.look.transform;
    return {&t.x, &t.y, &t.z, &t.rotation, &t.tiltX, &t.tiltY};
}

std::vector<Micros> keyTimes(std::span<Animated* const> numbers) {
    std::vector<Micros> all, times;
    for (const Animated* number : numbers) {
        for (const Keyframe& key : number->keys()) all.push_back(key.at);
    }
    std::sort(all.begin(), all.end());
    for (const Micros at : all) {
        if (times.empty() || at - times.back() > timeline::kKeyframeReach) times.push_back(at);
    }
    return times;
}

void setTogether(std::span<Animated* const> all, std::span<Animated* const> numbers, std::span<const float> values, Micros time) {
    const std::vector<Micros> times = keyTimes(all);
    for (size_t i = 0; i < numbers.size() && i < values.size(); i++) {
        Animated& number = *numbers[i];
        if (std::fabs(number.at(time) - values[i]) < kUnchanged) continue;
        joinIn(number, times);
        number.set(time, values[i]);
    }
}

void keyTogether(std::span<Animated* const> numbers, Micros time, bool on) {
    for (Animated* number : numbers) {
        if (on) number->addKeyAt(time);
        else number->removeKey(time);
    }
}

void setEasing(std::span<Animated* const> numbers, std::optional<Micros> time, const Easing& easing) {
    for (Animated* number : numbers) {
        if (time) number->setEasing(*time, easing);
        else number->setEasings(easing);
    }
}

void setTurn(std::span<Animated* const> numbers, std::optional<Micros> time, Bend::Turn turn) {
    for (Animated* number : numbers) {
        const Keyframe* from = time ? number->segmentAt(*time) : nullptr;
        if (time && from == nullptr) continue;
        const Micros first = time ? from->at : 0;
        const Keyframe* to = time ? number->after(first) : nullptr;
        for (const Keyframe& key : std::vector<Keyframe>(number->keys())) {
            if (!time || key.at == first || (to != nullptr && key.at == to->at)) number->setBend(key.at, {turn});
        }
    }
}

void bendThrough(std::span<Animated* const> all, std::span<Animated* const> numbers, Micros time, bool out, std::span<const float> handle) {
    const std::vector<Micros> times = keyTimes(all);
    const auto isHere = [time](Micros at) { return std::llabs(at - time) <= timeline::kKeyframeReach; };
    const auto here = std::find_if(times.begin(), times.end(), isHere);
    if (here == times.end()) return;
    const bool isFirst = here == times.begin(), isLast = here + 1 == times.end();
    // As long as its way takes, so that the speed is the same on both sides of the keyframe.
    const double before = isFirst ? 0 : toSeconds(*here - *(here - 1)), after = isLast ? 0 : toSeconds(*(here + 1) - *here);
    const auto other = isFirst || isLast ? 0.0f : static_cast<float>(out ? before / after : after / before);
    for (size_t i = 0; i < numbers.size() && i < handle.size(); i++) {
        Animated& number = *numbers[i];
        joinIn(number, times);
        if (number.keyAt(time) == nullptr) number.addKeyAt(time);
        const float there = -handle[i] * other;
        number.setBend(time, {Bend::Turn::Free, out ? there : handle[i], out ? handle[i] : there});
    }
}

}  // namespace kortavo::edit
