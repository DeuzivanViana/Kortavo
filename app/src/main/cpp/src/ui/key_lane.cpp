#include "ui/key_lane.h"

#include <cstdlib>

#include "edit/together.h"

namespace kortavo::ui {

using timeline::Clip;

void KeyLane::draw(Painter& p, Rect rect) {
    if (session_.selected() == nullptr) return;
    Clip clip = *session_.selected();
    const std::vector<Micros> times = edit::keyTimes(edit::poseOf(clip));
    const Micros local = session_.localTime(clip);
    const auto isHere = [local](Micros at) { return std::llabs(at - local) <= timeline::kKeyframeReach; };
    const auto here = std::find_if(times.begin(), times.end(), isHere);
    const auto after = std::find_if(times.begin(), times.end(), [&](Micros at) { return at > local && !isHere(at); });
    const auto before = std::find_if(times.rbegin(), times.rend(), [&](Micros at) { return at < local && !isHere(at); });
    const auto go = [&](const Rect& place, Icon icon, bool possible, Micros at) {
        p.iconButton(place, icon, [this, to = clip.start + std::min(at, clip.duration - 1)] {
            session_.pause();
            session_.seek(to);
        }, color::text, possible);
    };

    p.button(rect.cutRight(p.u(42)).inset(0, p.u(2)), Icon::Smooth, "Flow: do not stop at each keyframe", [this, enough = times.size() > 1] {
        if (!enough) return session_.say("Set keyframes at two moments first");
        session_.change([this](timeline::Project& project) { edit::flow(edit::poseOf(*project.clip(session_.selection()))); });
        session_.say("The movement no longer stops at each keyframe");
    });
    rect.cutRight(p.u(4));
    const bool isKey = here != times.end();
    p.iconButton(rect.cutRight(p.u(34)), isKey ? Icon::KeyframeOn : Icon::Keyframe, [this, isKey] {
        session_.pause();
        session_.change([this, isKey](timeline::Project& project) {
            Clip& changed = *project.clip(session_.selection());
            edit::keyTogether(edit::poseOf(changed), session_.localTime(changed), !isKey);
        });
    }, color::key);
    go(rect.cutLeft(p.u(30)), Icon::Previous, before != times.rend(), before == times.rend() ? 0 : *before);
    go(rect.cutRight(p.u(30)), Icon::Next, after != times.end(), after == times.end() ? 0 : *after);

    const Rect line = rect.inset(p.u(8), 0);
    const auto length = static_cast<float>(std::max<Micros>(clip.duration, 1));
    const float middle = line.center().y;
    const auto placeOf = [&](Micros at) { return line.x + line.w * std::clamp(static_cast<float>(at) / length, 0.0f, 1.0f); };
    p.canvas.fill({line.x, middle - p.u(1.5f), line.w, p.u(3)}, color::line, p.u(1.5f));
    if (times.size() > 1) p.canvas.fill({placeOf(times.front()), middle - p.u(1.5f), placeOf(times.back()) - placeOf(times.front()), p.u(3)}, color::key, p.u(1.5f));
    for (const Micros at : times) p.icon(Rect{placeOf(at), middle, 0, 0}.inset(-p.u(8), -p.u(8)), Icon::KeyframeOn, isHere(at) ? color::bright : color::key, 16);
    p.canvas.fill({placeOf(local) - p.u(1), line.y + p.u(3), p.u(2), line.h - p.u(6)}, color::bright, p.u(1));
    const Micros start = clip.start, last = clip.end() - 1;
    p.onTouch(line, [this, line, length, start, last](Point at) {
        session_.pause();
        session_.seek(std::clamp(start + static_cast<Micros>((at.x - line.x) / line.w * length), start, last));
    });
    p.onDrag(line, {.begin = [this](Point) {
                        session_.pause();
                        from_ = session_.playhead();
                    },
                    .move = [this, line, length, start, last](Point, Point delta) { session_.seek(std::clamp(from_ + static_cast<Micros>(delta.x / line.w * length), start, last)); },
                    .end = {}}, Axis::Across);
}

}  // namespace kortavo::ui
