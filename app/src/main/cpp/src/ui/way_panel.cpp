#include <array>

#include "edit/together.h"
#include "ui/ease_curve.h"
#include "ui/key_lane.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Animated;
using timeline::Bend;
using timeline::Clip;
using timeline::Easing;
using timeline::Keyframe;

// How a camera or a layer goes through its keyframes: straight or in curves, and how fast. For the way between two of them,
// or for all at once.
class WayPanel final : public ClipPanel {
public:
    explicit WayPanel(Desk& desk) : ClipPanel(desk), lane_(desk, false) {}

    std::string_view title() const override { return "Path and speed"; }
    float height() const override { return 400; }

    void draw(Painter& p, Rect rect) override {
        drawReach(p, rect.cutTop(p.u(32)));
        rect.cutTop(p.u(6));
        lane_.draw(p, rect.cutBottom(p.u(KeyLane::kHeight)));
        rect.cutBottom(p.u(4));
        const Keyframe* key = nullptr;
        const Animated* number = moving(key);
        if (number == nullptr) {
            p.paragraph(rect.inset(p.u(2), p.u(6)), "Go between two keyframes to choose how it moves there.", Font::Small, color::muted);
            return;
        }
        drawTurns(p, rect.cutTop(p.u(32)));
        rect.cutTop(p.u(6));
        drawSpeeds(p, rect.cutBottom(p.u(32)), *key);
        rect.cutBottom(p.u(6));
        const Keyframe* next = number->after(key->at);
        if (next == nullptr) return;
        curve_.draw(p, rect, {number->easingAt(local()), {"0%", "50%", "100%"}, key->at, next->at, local()}, [this](const Easing& to) { ease(to); }, [this] { session().release(); });
    }

private:
    // The first number that goes somewhere at the playhead, which stands for all: they share their moments. One that really
    // changes before one that only has keyframes there.
    const Animated* moving(const Keyframe*& key) const {
        Clip copy = clip();
        const Animated* found = nullptr;
        size_t place = 0;
        const edit::Numbers pose = edit::poseOf(copy);
        for (size_t i = 0; i < pose.size(); i++) {
            const Keyframe* from = pose[i]->segmentAt(local());
            if (from == nullptr) continue;
            const Keyframe* to = pose[i]->after(from->at);
            const bool changes = to != nullptr && to->value != from->value;
            if (found != nullptr && !changes) continue;
            found = pose[i];
            place = i;
            if (changes) break;
        }
        if (found == nullptr) return nullptr;
        shown_ = *pose[place];
        key = shown_.segmentAt(local());
        return &shown_;
    }

    std::optional<Micros> reach(Micros at) const { return everywhere_ ? std::nullopt : std::optional(at); }

    void drawReach(Painter& p, Rect rect) {
        const float gap = p.u(6);
        p.chip(rect.cutLeft((rect.w - gap) / 2), "Between 2 keyframes", !everywhere_, [this] { everywhere_ = false; });
        rect.cutLeft(gap);
        p.chip(rect, "All keyframes", everywhere_, [this] { everywhere_ = true; });
    }

    void drawTurns(Painter& p, Rect rect) {
        static constexpr std::array<std::string_view, 2> kNames{"Straight path", "Curved path"};
        static constexpr std::array<Bend::Turn, 2> kTurns{Bend::Turn::Sharp, Bend::Turn::Round};
        const float gap = p.u(6), width = (rect.w - gap) / 2;
        for (size_t i = 0; i < kNames.size(); i++) {
            p.chip(rect.cutLeft(width), kNames[i], isTurned(kTurns[i]), [this, turn = kTurns[i]] {
                apply([&](Clip& c) { edit::setTurn(edit::bendingOf(c), reach(session().localTime(c)), turn); });
            });
            rect.cutLeft(gap);
        }
    }

    // True when it goes so through all keyframes that are meant. One bent by hand is curved too.
    bool isTurned(Bend::Turn turn) const {
        Clip copy = clip();
        bool any = false;
        for (const Animated* number : edit::bendingOf(copy)) {
            const Keyframe* from = number->segmentAt(local());
            const Keyframe* to = from == nullptr ? nullptr : number->after(from->at);
            for (const Keyframe& key : number->keys()) {
                if (!everywhere_ && &key != from && &key != to) continue;
                any = true;
                if ((key.bend.turn == Bend::Turn::Sharp) != (turn == Bend::Turn::Sharp)) return false;
            }
        }
        return any;
    }

    void drawSpeeds(Painter& p, const Rect& rect, const Keyframe& key) {
        const std::span<const timeline::EasingEntry> ways = timeline::easings();
        std::vector<std::string_view> names;
        int current = -1;
        for (const timeline::EasingEntry& way : ways) {
            if (way.easing == key.easing) current = static_cast<int>(names.size());
            names.push_back(way.label);
        }
        p.chips(rect, names, current, ways_, [this, ways](int i) {
            ease(ways[static_cast<size_t>(i)].easing);
            session().release();
        });
    }

    void ease(const Easing& to) const {
        session().tweak("way", [&](Clip& changed, Micros at) { edit::setEasing(edit::poseOf(changed), reach(at), to); });
    }

    bool everywhere_ = false;
    KeyLane lane_;
    EaseCurve curve_;
    Scroll ways_;
    mutable Animated shown_;  // of this frame
};

}  // namespace

PanelPtr way(Desk& desk) { return std::make_unique<WayPanel>(desk); }

}  // namespace kortavo::ui::panels
