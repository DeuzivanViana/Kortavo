#include "timeline/animated.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kortavo::timeline {
namespace {

using Turn = Bend::Turn;

// A cubic curve of one number.
struct Curve {
    float from, first, second, to;

    // Before its beginning and behind its end it goes straight on: an easing may overshoot.
    float at(float s) const {
        if (s < 0) return from + 3 * (first - from) * s;
        if (s > 1) return to + 3 * (to - second) * (s - 1);
        const float r = 1 - s;
        return r * r * r * from + 3 * r * r * s * first + 3 * r * s * s * second + s * s * s * to;
    }
};

float mix(float a, float b, float s) { return a + (b - a) * s; }
float slope(const Keyframe& from, const Keyframe& to) { return (to.value - from.value) / static_cast<float>(toSeconds(to.at - from.at)); }
float partBetween(const Keyframe& from, const Keyframe& to, Micros time) { return static_cast<float>(static_cast<double>(time - from.at) / static_cast<double>(to.at - from.at)); }

}  // namespace

float Animated::at(Micros time) const {
    if (keys_.empty()) return base_;
    if (time <= keys_.front().at) return keys_.front().value;
    if (time >= keys_.back().at) return keys_.back().value;
    const auto next = std::upper_bound(keys_.begin(), keys_.end(), time, [](Micros t, const Keyframe& key) { return t < key.at; });
    const Keyframe& from = *(next - 1);
    const auto i = static_cast<size_t>(next - keys_.begin()) - 1;
    const float done = easingOf(i).at(partBetween(from, *next, time));
    if (!isBent(i)) return mix(from.value, next->value, done);
    return Curve{from.value, from.value + handleOut(i), next->value + handleIn(i + 1), next->value}.at(done);
}

// ---------------------------------------------------------------- between neighbours

// So that it never goes past a value between two others (Fritsch and Butland).
float Animated::passSpeed(size_t i) const {
    if (i == 0 || i + 1 == keys_.size() || keys_[i - 1].easing.kind != Easing::Kind::Glide || keys_[i].easing.kind != Easing::Kind::Glide) return 0;
    const float before = slope(keys_[i - 1], keys_[i]), after = slope(keys_[i], keys_[i + 1]);
    if (before * after <= 0) return 0;
    const auto first = static_cast<float>(toSeconds(keys_[i].at - keys_[i - 1].at)), second = static_cast<float>(toSeconds(keys_[i + 1].at - keys_[i].at));
    const float a = 2 * second + first, b = second + 2 * first;
    return (a + b) / (a / before + b / after);
}

Easing Animated::easingOf(size_t i) const {
    const Easing& easing = keys_[i].easing;
    if (easing.kind != Easing::Kind::Glide) return easing;
    Easing glide{Easing::Kind::Curve, 1.0f / 3, 0, 2.0f / 3, 1};
    if (isBent(i)) {
        // The handles carry the speed from one way into the next; it only has to rest at both ends.
        if (i > 0 && keys_[i - 1].easing.kind == Easing::Kind::Glide) glide.y1 = 1.0f / 3;
        if (i + 2 < keys_.size() && keys_[i + 1].easing.kind == Easing::Kind::Glide) glide.y2 = 2.0f / 3;
    } else if (const float whole = slope(keys_[i], keys_[i + 1]); whole != 0) {
        glide.y1 = passSpeed(i) / whole / 3;
        glide.y2 = 1 - passSpeed(i + 1) / whole / 3;
    }
    return glide;
}

// Through a round keyframe it goes in the direction from the one before to the one after (Catmull and Rom). At both ends
// the direction is whatever the other end of the way asks for.
float Animated::handleIn(size_t i) const {
    const Keyframe& key = keys_[i];
    if (key.bend.turn == Turn::Free) return key.bend.in;
    if (i == 0) return 0;
    const Keyframe& before = keys_[i - 1];
    if (key.bend.turn == Turn::Sharp) return (before.value - key.value) / 3;
    if (i + 1 < keys_.size()) return -slope(before, keys_[i + 1]) * static_cast<float>(toSeconds(key.at - before.at)) / 3;
    if (i == 1 && before.bend.turn == Turn::Round) return (before.value - key.value) / 3;
    return (before.value + handleOut(i - 1) - key.value) / 2;
}

float Animated::handleOut(size_t i) const {
    const Keyframe& key = keys_[i];
    if (key.bend.turn == Turn::Free) return key.bend.out;
    if (i + 1 == keys_.size()) return 0;
    const Keyframe& after = keys_[i + 1];
    if (key.bend.turn == Turn::Sharp) return (after.value - key.value) / 3;
    if (i > 0) return slope(keys_[i - 1], after) * static_cast<float>(toSeconds(after.at - key.at)) / 3;
    if (keys_.size() == 2 && after.bend.turn == Turn::Round) return (after.value - key.value) / 3;
    return (after.value + handleIn(i + 1) - key.value) / 2;
}

Animated Animated::fixed() const {
    Animated same = *this;
    for (size_t i = 0; i < keys_.size(); i++) {
        if (i + 1 < keys_.size()) same.keys_[i].easing = easingOf(i);
        if (keys_[i].bend.turn == Turn::Round) same.keys_[i].bend = {Turn::Free, handleIn(i), handleOut(i)};
    }
    return same;
}

Keyframe Animated::joining(Micros time, float value) const {
    Keyframe key{time, value, {}, {}};
    if (keys_.empty()) return key;
    const auto next = std::upper_bound(keys_.begin(), keys_.end(), time, [](Micros t, const Keyframe& k) { return t < k.at; });
    const Keyframe& beside = next == keys_.begin() ? *next : *(next - 1);
    if (beside.easing.kind == Easing::Kind::Glide) key.easing = beside.easing;
    if (beside.bend.turn != Turn::Sharp) key.bend.turn = Turn::Round;
    return key;
}

// ---------------------------------------------------------------- changes

void Animated::set(Micros time, float value) {
    if (!std::isfinite(value)) return;  // it would never go away again
    if (keys_.empty()) base_ = value;
    else addKey(joining(time, value));
}

void Animated::addKeyAt(Micros time) { addKey(joining(time, at(time))); }

void Animated::addKey(Keyframe key) {
    if (!std::isfinite(key.value)) return;
    if (!std::isfinite(key.bend.in) || !std::isfinite(key.bend.out)) key.bend = {};
    if (const Keyframe* near = keyAt(key.at)) {
        Keyframe& kept = keys_[static_cast<size_t>(near - keys_.data())];
        kept.value = key.value;
        return;
    }
    const auto place = std::upper_bound(keys_.begin(), keys_.end(), key.at, [](Micros t, const Keyframe& k) { return t < k.at; });
    keys_.insert(place, key);
}

const Keyframe* Animated::keyAt(Micros time) const {
    const Keyframe* best = nullptr;
    for (const Keyframe& key : keys_) {
        const Micros distance = std::llabs(key.at - time);
        if (distance <= kKeyframeReach && (best == nullptr || distance < std::llabs(best->at - time))) best = &key;
    }
    return best;
}

void Animated::removeKey(Micros time) {
    const Keyframe* key = keyAt(time);
    if (key == nullptr) return;
    base_ = key->value;
    keys_.erase(keys_.begin() + (key - keys_.data()));
}

void Animated::clearKeys(Micros time) {
    base_ = at(time);
    keys_.clear();
}

Micros Animated::moveKey(Micros from, Micros to) {
    const Keyframe* found = keyAt(from);
    if (found == nullptr) return from;
    const auto i = static_cast<size_t>(found - keys_.data());
    const Micros room = kKeyframeReach + 1;
    const Micros lowest = i == 0 ? 0 : keys_[i - 1].at + room;
    const Micros highest = i + 1 < keys_.size() ? keys_[i + 1].at - room : std::max(to, lowest);
    // In a clip that got faster they may be nearer to each other than a finger could put them.
    if (lowest <= highest) keys_[i].at = std::clamp(to, lowest, highest);
    return keys_[i].at;
}

const Keyframe* Animated::segmentAt(Micros time) const {
    for (size_t i = 0; i + 1 < keys_.size(); i++) {
        if (time >= keys_[i].at && time < keys_[i + 1].at) return &keys_[i];
    }
    // On the last keyframe, or a hair before the first, a finger means the way beside it.
    if (keys_.size() < 2) return nullptr;
    if (keyAt(time) == &keys_.front()) return &keys_.front();
    if (keyAt(time) == &keys_.back()) return &keys_[keys_.size() - 2];
    return nullptr;
}

void Animated::setEasing(Micros time, const Easing& easing) {
    if (const Keyframe* key = segmentAt(time)) keys_[static_cast<size_t>(key - keys_.data())].easing = easing;
}

void Animated::setEasings(const Easing& easing) {
    for (Keyframe& key : keys_) key.easing = easing;
}

Easing Animated::easingAt(Micros time) const {
    const Keyframe* key = segmentAt(time);
    return key == nullptr ? Easing{} : easingOf(static_cast<size_t>(key - keys_.data()));
}

void Animated::setBend(Micros time, const Bend& bend) {
    if (!std::isfinite(bend.in) || !std::isfinite(bend.out)) return;
    if (const Keyframe* key = keyAt(time)) keys_[static_cast<size_t>(key - keys_.data())].bend = bend;
}

Bend Animated::bendAt(Micros time) const {
    const Keyframe* key = keyAt(time);
    if (key == nullptr) return {};
    const auto i = static_cast<size_t>(key - keys_.data());
    return {key->bend.turn, handleIn(i), handleOut(i)};
}

const Keyframe* Animated::before(Micros time) const {
    const Keyframe *here = keyAt(time), *best = nullptr;
    for (const Keyframe& key : keys_) {
        if (key.at < time && &key != here) best = &key;
    }
    return best;
}

const Keyframe* Animated::after(Micros time) const {
    const Keyframe* here = keyAt(time);
    for (const Keyframe& key : keys_) {
        if (key.at > time && &key != here) return &key;
    }
    return nullptr;
}

Animated Animated::from(Micros time) const {
    Animated part(at(time));
    if (keys_.empty()) return part;
    const std::vector<Keyframe> keys = fixed().keys_;
    const auto next = std::lower_bound(keys.begin(), keys.end(), time, [](const Keyframe& key, Micros t) { return key.at < t; });
    for (auto key = next; key != keys.end(); ++key) part.keys_.push_back({key->at - time, key->value, key->easing, key->bend});
    if (next != keys.begin() && next != keys.end() && next->at > time) {
        const Keyframe& before = *(next - 1);
        const float gone = partBetween(before, *next, time);
        Keyframe cut{0, at(time), before.easing.from(gone), {}};
        if (const auto i = static_cast<size_t>(next - keys.begin()) - 1; isBent(i)) {
            const Curve way{before.value, before.value + handleOut(i), next->value + handleIn(i + 1), next->value};
            const float s = std::clamp(before.easing.at(gone), 0.0f, 1.0f), last = mix(way.second, way.to, s);
            cut.bend = {Turn::Free, 0, mix(mix(way.first, way.second, s), last, s) - cut.value};
            part.keys_.front().bend = {Turn::Free, last - way.to, handleOut(i + 1)};
        }
        part.keys_.insert(part.keys_.begin(), cut);
    }
    if (part.keys_.empty()) part.keys_.push_back({0, at(time), {}, {}});
    return part;
}

Animated Animated::until(Micros time) const {
    Animated part(base_);
    if (keys_.empty()) return part;
    const std::vector<Keyframe> keys = fixed().keys_;
    for (const Keyframe& key : keys) {
        if (key.at < time) part.keys_.push_back(key);
    }
    if (part.keys_.size() == keys.size()) return part;
    Keyframe cut{time, at(time), {}, {}};
    if (!part.keys_.empty()) {
        const size_t i = part.keys_.size() - 1;
        Keyframe& before = part.keys_[i];
        const float gone = partBetween(before, keys[i + 1], time);
        if (isBent(i)) {
            const Curve way{before.value, before.value + handleOut(i), keys[i + 1].value + handleIn(i + 1), keys[i + 1].value};
            const float s = std::clamp(before.easing.at(gone), 0.0f, 1.0f), first = mix(way.from, way.first, s);
            cut.bend = {Turn::Free, mix(first, mix(way.first, way.second, s), s) - cut.value, 0};
            before.bend = {Turn::Free, handleIn(i), first - way.from};
        }
        before.easing = before.easing.until(gone);
    }
    part.keys_.push_back(cut);
    return part;
}

float Animated::highest() const {
    if (keys_.empty()) return base_;
    return std::max_element(keys_.begin(), keys_.end(), [](const Keyframe& a, const Keyframe& b) { return a.value < b.value; })->value;
}

void Animated::scale(float factor) {
    base_ *= factor;
    for (Keyframe& key : keys_) {
        key.value *= factor;
        key.bend.in *= factor;
        key.bend.out *= factor;
    }
}

}  // namespace kortavo::timeline
