#include "edit/pins.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::Asset;
using timeline::Carry;
using timeline::Clip;
using timeline::Pin;
using timeline::Project;
using timeline::Spot;
using timeline::Target;
using timeline::TargetId;
using timeline::TargetPath;
using timeline::Transform;

constexpr Micros kKeyStep = kSecond / 15;
constexpr float kSmallest = 0.001f;

Target* targetOf(Project& project, TargetId id) { return const_cast<Target*>(std::as_const(project).target(id)); }

// Every moment one of them has a keyframe at.
std::set<Micros> momentsOf(std::initializer_list<const Animated*> numbers) {
    std::set<Micros> moments;
    for (const Animated* number : numbers) {
        for (const timeline::Keyframe& key : number->keys()) moments.insert(key.at);
    }
    return moments;
}

// The layer's own numbers become those it is seen with at one moment, and so do its keyframes.
void takeOver(Transform& own, const Carry& carry) {
    const Animated x = own.x, y = own.y;
    if (carry.moves) {
        const Carry::Place base = carry.carried(x.base(), y.base());
        if (!x.isAnimated()) own.x = base.x;
        if (!y.isAnimated()) own.y = base.y;
        if (x.isAnimated() || y.isAnimated()) {
            for (const Micros at : momentsOf({&x, &y})) {
                const Carry::Place to = carry.carried(x.at(at), y.at(at));
                const auto easingOf = [at](const Animated& number) {
                    const timeline::Keyframe* key = number.segmentAt(at);
                    return key == nullptr ? timeline::Easing{} : key->easing;
                };
                const timeline::Easing easing = easingOf(x.isAnimated() ? x : y);
                own.x.addKey({at, to.x, easing});
                own.y.addKey({at, to.y, easing});
            }
        }
    }
    const auto change = [](Animated& number, auto how) {
        if (!number.isAnimated()) number = how(number.base());
        else for (const timeline::Keyframe& key : std::vector<timeline::Keyframe>(number.keys())) number.addKey({key.at, how(key.value), key.easing});
    };
    change(own.scale, [&](float value) { return value * carry.scale; });
    change(own.rotation, [&](float value) { return value + carry.turn; });
}

}  // namespace

std::string nextTargetName(const Project& project) {
    std::set<std::string> names;
    for (const Asset& asset : project.assets) {
        for (const Target& target : asset.targets) names.insert(target.name);
    }
    for (int number = 1;; number++) {
        if (std::string name = "Target " + std::to_string(number); !names.contains(name)) return name;
    }
}

TargetId addTarget(Project& project, timeline::AssetId id, float width, float height, TargetPath path) {
    const std::string name = nextTargetName(project);
    for (Asset& asset : project.assets) {
        if (asset.id != id) continue;
        const auto target = project.newId<TargetId>();
        asset.targets.push_back({target, name, width, height, {std::make_shared<const TargetPath>(std::move(path))}});
        return target;
    }
    return TargetId::None;
}

void correctTarget(Project& project, TargetId id, float height, TargetPath path) {
    Target* target = targetOf(project, id);
    if (target == nullptr || !target->path || path.spots.empty()) return;
    const TargetPath& old = *target->path;
    const auto known = [&old](Micros time) { return old.spots[static_cast<size_t>(std::clamp<Micros>((time - old.from + old.step / 2) / old.step, 0, static_cast<Micros>(old.spots.size()) - 1))]; };
    // The new part goes on from the size and turn there were, so that nothing jumps there.
    const float size = height / std::max(target->height, kSmallest), turn = known(path.from).turn;
    const Micros kept = std::max<Micros>((path.from - old.from) / path.step, 0);
    TargetPath all{path.from - kept * path.step, path.step, {}};
    for (Micros i = 0; i < kept; i++) all.spots.push_back(known(all.from + i * all.step));
    for (Spot spot : path.spots) {
        spot.size *= size;
        spot.turn += turn;
        all.spots.push_back(spot);
    }
    target->path = {std::make_shared<const TargetPath>(std::move(all))};
}

void removeTarget(Project& project, TargetId id) {
    for (Asset& asset : project.assets) std::erase_if(asset.targets, [id](const Target& target) { return target.id == id; });
    timeline::forEachClip(project.tracks, [id](Clip& clip) {
        if (clip.pin.target == id) clip.pin = {};
    });
}

void pin(Clip& clip, TargetId target, timeline::ClipId video, const Spot& now, const Carry& before) {
    takeOver(clip.look.transform, before);
    clip.pin.target = target;
    clip.pin.clip = video;
    clip.pin.from = now;
}

void unpin(Clip& clip, const Carry& carry) {
    takeOver(clip.look.transform, carry);
    clip.pin = {};
}

void turnIntoKeys(Clip& clip, const std::function<Carry(Micros local)>& carryAt) {
    if (!clip.pin) return;
    Transform& own = clip.look.transform;
    const Transform before = own;
    const Pin pin = std::exchange(clip.pin, {});
    if (pin.place) {
        own.x = 0;
        own.y = 0;
    }
    if (pin.size) own.scale = 1;
    if (pin.turn) own.rotation = 0;
    if (pin.hides) own.opacity = 1;
    const timeline::Easing straight = timeline::easingNamed("linear"), hold = timeline::easingNamed("hold");
    float turn = 0;
    for (Micros at = 0;; at = std::min(at + kKeyStep, clip.duration)) {
        const Carry carry = carryAt(at);
        // The short way around: a turn over 180 degrees comes back as one under -180.
        turn += std::remainder(carry.turn - turn, 360.0f);
        if (pin.place) {
            const Carry::Place place = carry.carried(before.x.at(at), before.y.at(at));
            own.x.addKey({at, place.x, straight});
            own.y.addKey({at, place.y, straight});
        }
        if (pin.size) own.scale.addKey({at, before.scale.at(at) * carry.scale, straight});
        if (pin.turn) own.rotation.addKey({at, before.rotation.at(at) + turn, straight});
        if (pin.hides) own.opacity.addKey({at, carry.hidden ? 0 : before.opacity.at(at), hold});
        if (at >= clip.duration) break;
    }
}

}  // namespace kortavo::edit
