#include "edit/together.h"

#include <algorithm>
#include <cmath>

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::Easing;
using timeline::Keyframe;

constexpr float kUnchanged = 0.00001f;

float slope(const Keyframe& from, const Keyframe& to) { return (to.value - from.value) / static_cast<float>(toSeconds(to.at - from.at)); }

// Of the curve in a keyframe, so that it never goes past a value between two others (Fritsch and Butland).
float speedAt(const std::vector<Keyframe>& keys, size_t i) {
    if (i == 0 || i + 1 == keys.size()) return 0;
    const float before = slope(keys[i - 1], keys[i]), after = slope(keys[i], keys[i + 1]);
    if (before * after <= 0) return 0;
    const auto first = static_cast<float>(toSeconds(keys[i].at - keys[i - 1].at)), second = static_cast<float>(toSeconds(keys[i + 1].at - keys[i].at));
    const float a = 2 * second + first, b = second + 2 * first;
    return (a + b) / (a / before + b / after);
}

void flow(Animated& number) {
    const std::vector<Keyframe> keys = number.keys();
    for (size_t i = 0; i + 1 < keys.size(); i++) {
        Easing easing{Easing::Kind::Curve, 1.0f / 3, 0, 2.0f / 3, 1};
        // The handles of a cubic curve, as parts of the way from one value to the other.
        if (const float whole = slope(keys[i], keys[i + 1]); whole != 0) {
            easing.y1 = speedAt(keys, i) / whole / 3;
            easing.y2 = 1 - speedAt(keys, i + 1) / whole / 3;
        }
        number.setEasing(keys[i].at, easing);
    }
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
        if (!number.isAnimated()) {
            const float still = number.base();
            for (const Micros at : times) number.addKey({at, still, {}});
        }
        number.set(time, values[i]);
    }
}

void keyTogether(std::span<Animated* const> numbers, Micros time, bool on) {
    for (Animated* number : numbers) {
        if (on) number->addKey({time, number->at(time), {}});
        else number->removeKey(time);
    }
}

void flow(std::span<Animated* const> numbers) {
    for (Animated* number : numbers) flow(*number);
}

}  // namespace kortavo::edit
