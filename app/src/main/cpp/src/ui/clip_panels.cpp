#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "captions/caption_track.h"
#include "edit/operations.h"
#include "edit/speed_ramps.h"
#include "render/catalog.h"
#include "studio/stabilizing.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;

std::string secondsText(Micros time) {
    char text[16];
    std::snprintf(text, sizeof text, "%.1fs", toSeconds(time));
    return text;
}

// ---------------------------------------------------------------- speed

// One speed for the whole clip, or a curve of them over what it shows of its file.
class SpeedPanel final : public ClipPanel {
public:
    explicit SpeedPanel(Desk& desk) : ClipPanel(desk), curved_(!media().curve.empty()) {}

    std::string_view title() const override { return "Speed"; }
    float height() const override { return curved_ ? 340 : 212; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<timeline::MediaContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        drawKinds(p, rect.cutTop(p.u(34)));
        rect.cutTop(p.u(6));
        drawChoices(p, rect.cutBottom(p.u(34)));
        rect.cutBottom(p.u(6));
        if (curved_) drawCurve(p, rect);
        else drawSpeed(p, rect);
    }

private:
    const timeline::MediaContent& media() const { return *clip().as<timeline::MediaContent>(); }

    void drawKinds(Painter& p, Rect rect) {
        static constexpr std::array<std::string_view, 2> kKinds{"One speed", "Curve"};
        if (curved_) {
            const int here = edit::speedPointAt(clip(), local());
            const Rect button = rect.cutRight(p.u(40));
            if (here < 0) p.button(button, Icon::Add, "Add a point here", [this] { setCurve(edit::withSpeedPoint(clip(), local())); }, ButtonStyle::Bare);
            else if (media().curve.size() > 1) p.button(button, Icon::Delete, "Take this point away", [this, here] { removePoint(here); }, ButtonStyle::Bare);
        }
        p.chips(rect, kKinds, curved_ ? 1 : 0, kinds_, [this](int i) {
            curved_ = i == 1;
            if (curved_ && media().curve.empty()) setCurve(edit::curveOf(edit::speedRamps().front(), clip()));
            if (!curved_ && !media().curve.empty()) set(1);
        });
    }

    void drawChoices(Painter& p, Rect rect) {
        const auto draw = [&](std::string_view name, bool on, std::function<void(Clip&)> change) {
            p.chip(rect.cutLeft(p.chipWidth(name)), name, on, [this, change = std::move(change)] { apply(change); });
            rect.cutLeft(p.u(8));
        };
        draw("Keep the pitch", media().keepPitch, [](Clip& c) {
            auto& m = *c.as<timeline::MediaContent>();
            m.keepPitch = !m.keepPitch;
        });
        // Only where there are too few pictures.
        const timeline::Asset* asset = session().project().asset(media().asset);
        const double slowest = media().curve.empty() ? media().speed : std::min_element(media().curve.begin(), media().curve.end(), [](const auto& a, const auto& b) { return a.speed < b.speed; })->speed;
        if (asset == nullptr || asset->kind != timeline::AssetKind::Video || (slowest >= 1 && !media().smooth)) return;
        draw("Smooth slow motion", media().smooth, [](Clip& c) {
            auto& m = *c.as<timeline::MediaContent>();
            m.smooth = !m.smooth;
        });
    }

    void drawSpeed(Painter& p, Rect rect) {
        static constexpr std::array<std::string_view, 8> kNames{"0.25x", "0.5x", "0.75x", "1x", "1.5x", "2x", "3x", "4x"};
        static constexpr std::array<double, 8> kSpeeds{0.25, 0.5, 0.75, 1, 1.5, 2, 3, 4};
        const double now = media().speed;
        const auto known = std::find(kSpeeds.begin(), kSpeeds.end(), now);
        p.chips(rect.cutTop(p.u(34)), kNames, known == kSpeeds.end() ? -1 : static_cast<int>(known - kSpeeds.begin()), speeds_, [this](int i) { set(kSpeeds[static_cast<size_t>(i)]); });
        rect.cutTop(p.u(4));
        // Each doubling is the same way on the line.
        studio::Session& session = this->session();
        p.slider(rect.cutTop(p.u(Column::kRow)), "Speed", static_cast<float>(std::log2(now)), {-3, 3, 0},
                 {speedText(now), [](std::string_view typed) {
                      const std::optional<float> times = numberIn(typed);
                      return times && *times > 0 ? std::optional(std::log2(*times)) : std::nullopt;
                  }},
                 [&session](float to) {
                     const double speed = std::round(std::exp2(to) * 20) / 20;
                     session.tweakProject("speed", [&](timeline::Project& project) { edit::setSpeed(project, session.selection(), speed); });
                 },
                 [&session] { session.release(); });
    }

    // Over the file from where the clip begins to where it ends: so a point stays under the finger while the clip grows.
    void drawCurve(Painter& p, Rect rect) {
        std::vector<std::string_view> names;
        for (const edit::SpeedRamp& ramp : edit::speedRamps()) names.push_back(ramp.label);
        p.chips(rect.cutTop(p.u(34)), names, edit::rampOf(clip()), ramps_, [this](int i) { setCurve(edit::curveOf(edit::speedRamps()[static_cast<size_t>(i)], clip())); });
        rect.cutTop(p.u(6));
        p.canvas.fill(rect, color::raised, p.u(radius::medium));
        const Rect box{rect.x + p.u(44), rect.y + p.u(12), rect.w - p.u(62), rect.h - p.u(34)};
        const Micros start = media().sourceStart, length = std::max<Micros>(timeline::sourceLength(media(), clip().duration), 1);
        const auto acrossOf = [&](double place) { return box.x + static_cast<float>((place - static_cast<double>(start)) / static_cast<double>(length)) * box.w; };
        const auto heightOf = [&](double speed) { return box.y + static_cast<float>((std::log2(timeline::kFastest) - std::log2(speed)) / kDoublings) * box.h; };
        for (const double speed : {timeline::kFastest, 3.0, 1.0, 0.3, timeline::kSlowest}) {
            const float y = heightOf(speed);
            p.canvas.line({box.x, y}, {box.right(), y}, color::line.withAlpha(speed == 1 ? 1 : 0.4f), p.u(1));
            p.label({rect.x, y - p.u(8), p.u(38), p.u(16)}, speedText(speed, "%.3gx"), Font::Small, speed == 1 ? color::muted : color::faint, Side::Right);
        }
        p.label({box.x, box.bottom() + p.u(3), box.w, p.u(18)}, "Clip: " + secondsText(clip().duration), Font::Small, color::muted, Side::Center);

        constexpr int kSteps = 96;
        const auto pointAt = [&](int i) {
            const double place = static_cast<double>(start) + static_cast<double>(length) * i / kSteps;
            return Point{acrossOf(place), heightOf(timeline::speedAt(media().curve, place))};
        };
        for (int i = 1; i <= kSteps; i++) p.canvas.line(pointAt(i - 1), pointAt(i), color::text, p.u(2));

        const float now = acrossOf(timeline::sourcePlaceAt(media(), static_cast<double>(std::clamp<Micros>(local(), 0, clip().duration))));
        p.canvas.line({now, box.y}, {now, box.bottom()}, color::accent.withAlpha(0.6f), p.u(1));
        p.onTouch(box, [this, box, start, length](Point at) { goTo(start + static_cast<Micros>((at.x - box.x) / box.w * static_cast<float>(length))); });

        const timeline::SpeedCurve& curve = media().curve;
        const int here = edit::speedPointAt(clip(), local());
        for (size_t i = 0; i < curve.size(); i++) {
            const Point dot{acrossOf(static_cast<double>(curve[i].at)), heightOf(curve[i].speed)};
            if (dot.x < box.x - 1 || dot.x > box.right() + 1) continue;  // cut off with that part of the file
            const bool on = static_cast<int>(i) == here;
            const float side = p.u(on ? 14 : 11);
            p.canvas.fill({dot.x - side / 2, dot.y - side / 2, side, side}, on ? color::accent : color::key, side / 2);
            if (on) {
                const float y = dot.y < box.y + p.u(20) ? dot.y + p.u(8) : dot.y - p.u(24), wide = p.u(48);
                p.label({std::clamp(dot.x - wide / 2, box.x, box.right() - wide), y, wide, p.u(16)}, speedText(curve[i].speed), Font::Small, color::accent, Side::Center);
            }
            const Rect touch = Rect{dot.x, dot.y, 0, 0}.inset(-p.u(18), -p.u(20));
            p.onTap(touch, [this, at = curve[i].at] { goTo(at); });
            p.onDrag(touch, {.begin = [this](Point) {
                                 session().pause();
                                 held_ = media().curve;
                             },
                             .move = [this, i, box, length](Point, Point delta) {
                                 if (i >= held_.size()) return;
                                 const Micros at = held_[i].at + static_cast<Micros>(delta.x / box.w * static_cast<float>(length));
                                 const double speed = held_[i].speed * std::exp2(-static_cast<double>(delta.y / box.h) * kDoublings);
                                 const timeline::SpeedCurve moved = edit::withSpeedPointMoved(held_, i, at, std::fabs(speed - 1) < kSticks ? 1 : speed);
                                 session().tweakProject("speed curve", [&](timeline::Project& project) { edit::setSpeedCurve(project, session().selection(), moved); });
                                 goTo(moved[i].at);
                             },
                             .end = [this](Point) { session().release(); }});
        }
    }

    static std::string speedText(double speed, const char* form = "%.2fx") {
        char text[16];
        std::snprintf(text, sizeof text, form, speed);
        return text;
    }

    // To where the clip shows this place of its file.
    void goTo(Micros place) const {
        const auto local = static_cast<Micros>(std::llround(timeline::localTimeOf(media(), static_cast<double>(place))));
        session().seek(clip().start + std::clamp<Micros>(local, 0, clip().duration - 1));
    }

    void set(double speed) const {
        session().change([&](timeline::Project& project) { edit::setSpeed(project, session().selection(), speed); });
    }
    void setCurve(const timeline::SpeedCurve& curve) const {
        session().change([&](timeline::Project& project) { edit::setSpeedCurve(project, session().selection(), curve); });
    }
    void removePoint(int point) const {
        timeline::SpeedCurve curve = media().curve;
        curve.erase(curve.begin() + point);
        setCurve(curve);
    }

    static constexpr double kSticks = 0.04;  // to the speed of the file
    const double kDoublings = std::log2(timeline::kFastest / timeline::kSlowest);

    bool curved_;
    timeline::SpeedCurve held_;  // as it was when a finger came down
    Scroll kinds_, speeds_, ramps_;
};

// ---------------------------------------------------------------- volume

class VolumePanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Volume"; }
    float height() const override { return 248; }

    void draw(Painter& p, Rect rect) override {
        const timeline::Sound& sound = clip().sound;
        const float half = static_cast<float>(toSeconds(clip().duration)) / 2, longest = std::min(half, 10.0f);
        animate(p, rect.cutTop(p.u(Column::kRow)), timeline::property("volume"));
        tune(p, rect.cutTop(p.u(Column::kRow)), "Fade in", static_cast<float>(toSeconds(sound.fadeIn)), {0, longest, 0}, secondsText(sound.fadeIn),
             [](Clip& c, Micros, float to) { c.sound.fadeIn = fromSeconds(to); });
        tune(p, rect.cutTop(p.u(Column::kRow)), "Fade out", static_cast<float>(toSeconds(sound.fadeOut)), {0, longest, 0}, secondsText(sound.fadeOut),
             [](Clip& c, Micros, float to) { c.sound.fadeOut = fromSeconds(to); });
        tune(p, rect.cutTop(p.u(Column::kRow)), "Under voices", sound.duck, {0, 1, 0},
             {percent(-sound.duck), [](std::string_view typed) {
                  const std::optional<float> part = numberIn(typed);
                  return part ? std::optional(std::abs(*part) / 100) : std::nullopt;
              }},
             [](Clip& c, Micros, float to) { c.sound.duck = to; });
        toggle(p, rect.cutTop(p.u(Column::kRow)), "Mute", sound.muted, [](Clip& c) { c.sound.muted = !c.sound.muted; });
    }
};

// ---------------------------------------------------------------- stabilizer

class SteadyPanel final : public ClipPanel {
public:
    explicit SteadyPanel(Desk& desk) : ClipPanel(desk) {
        if (clip().as<timeline::MediaContent>()->steady == 0) turnOn();
    }

    std::string_view title() const override { return "Stabilize"; }
    float height() const override { return 176; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<timeline::MediaContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        const float steady = clip().as<timeline::MediaContent>()->steady;
        const bool on = steady > 0;
        p.toggle(rect.cutTop(p.u(Column::kRow)), "Hold the picture still", on, [this, on] {
            if (on) apply([](Clip& c) { c.as<timeline::MediaContent>()->steady = 0; });
            else turnOn();
        });
        if (!on) return;
        tune(p, rect.cutTop(p.u(Column::kRow)), "Strength", steady, {0.05f, 1, 0.5f}, percent(steady), [](Clip& c, Micros, float to) { c.as<timeline::MediaContent>()->steady = std::max(to, 0.05f); });
        p.paragraph(rect.cutTop(p.u(34)), "A stronger one also calms slow movements, and shows a little less of the picture.", Font::Small, color::faint);
    }

private:
    void turnOn() const { studio::stabilize(session(), host().worker()); }
};

// ---------------------------------------------------------------- animation

// Captions all move the same way, so a change of one goes to every one.
class AnimationPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return isCaption() ? "Animation of the captions" : "Animation"; }
    float height() const override { return isText() ? 376 : 332; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 3> kTabs{"In", "Out", "All the time"};
        p.chips(rect.cutTop(p.u(32)), kTabs, static_cast<int>(tab_), tabs_, [this](int i) {
            tab_ = static_cast<Tab>(i);
            list_ = {};
        });
        rect.cutTop(p.u(6));
        if (isText()) {
            static constexpr std::array<std::string_view, 4> kUnits{"All", "Whole text", "Words", "Letters"};  // as render::Unit, after the first
            p.chips(rect.cutTop(p.u(32)), kUnits, unit_, units_, [this](int i) {
                unit_ = i;
                list_ = {};
            });
            rect.cutTop(p.u(6));
        }
        drawBlur(p, rect.cutBottom(p.u(Column::kRow)));
        if (tab_ != Tab::Loop) drawLength(p, rect.cutBottom(p.u(Column::kRow)));
        const timeline::Motion& motion = clip().look.motion;
        const std::string& current = tab_ == Tab::In ? motion.in : tab_ == Tab::Out ? motion.out : motion.loop;
        Front& front = tab_ == Tab::Loop ? loops_ : entrances_;
        front.draw(p, rect, tab_ == Tab::Loop ? fitting(render::loops()) : fitting(render::entrances()), current, true, unit_ == 0, list_, [this](const std::string& id) { pick(id); }, tab_ == Tab::Out);
    }

private:
    enum class Tab { In, Out, Loop };

    bool isText() const { return clip().as<timeline::TextContent>() != nullptr; }
    bool isCaption() const { return session().project().trackOf(clip().id)->kind == timeline::TrackKind::Caption; }

    template <typename Entries>
    std::vector<Tile> fitting(const Entries& entries) const {
        std::vector<Tile> tiles;
        for (const auto& entry : entries) {
            bool textOnly = entry.unit != render::Unit::Whole;
            if constexpr (requires { entry.textOnly; }) textOnly |= entry.textOnly;
            if ((isText() || !textOnly) && (!isText() || unit_ == 0 || static_cast<int>(entry.unit) == unit_ - 1)) tiles.push_back({entry.id, entry.label});
        }
        return tiles;
    }

    void drawLength(Painter& p, const Rect& rect) {
        const bool in = tab_ == Tab::In;
        const timeline::Motion& motion = clip().look.motion;
        const Micros time = in ? motion.inTime : motion.outTime;
        // Of captions, each is another length: the movement takes half of a short one.
        const float most = isCaption() ? 2.0f : std::clamp(static_cast<float>(toSeconds(clip().duration)) / 2, 0.2f, 5.0f);
        studio::Session& session = this->session();
        p.slider(rect, "Length", static_cast<float>(toSeconds(time)), {0.1f, most, 0.1f}, secondsText(time),
                 [&session, in, id = clip().id](float to) {
                     session.tweakProject("Length", [&](timeline::Project& project) {
                         timeline::Motion& moved = project.clip(id)->look.motion;
                         (in ? moved.inTime : moved.outTime) = fromSeconds(to);
                         captions::shareStyle(project, id);
                     });
                 },
                 [&session] { session.release(); });
    }

    // Of everything that moves the clip, its keyframes and a camera too.
    void drawBlur(Painter& p, const Rect& rect) {
        const float blur = clip().look.motion.blur;
        studio::Session& session = this->session();
        p.slider(rect, "Motion blur", blur, {0, 1, 0}, percent(blur),
                 [&session, id = clip().id](float to) {
                     session.tweakProject("Motion blur", [&](timeline::Project& project) {
                         project.clip(id)->look.motion.blur = to;
                         captions::shareStyle(project, id);
                     });
                 },
                 [&session] { session.release(); });
    }

    void pick(const std::string& id) {
        session().change([&](timeline::Project& project) {
            timeline::Motion& motion = project.clip(clip().id)->look.motion;
            (tab_ == Tab::In ? motion.in : tab_ == Tab::Out ? motion.out : motion.loop) = id;
            captions::shareStyle(project, clip().id);
        });
        // Shows it at once, from just before.
        const Clip& c = clip();
        session().seek(tab_ == Tab::Out ? std::max(c.start, c.end() - c.look.motion.outTime - kSecond / 4) : c.start);
        if (!id.empty()) session().play();
    }

    Tab tab_ = Tab::In;
    int unit_ = 0;
    Front entrances_{host(), engine::SampleKind::Entrance}, loops_{host(), engine::SampleKind::Loop};
    Scroll tabs_, units_, list_;
};

// ---------------------------------------------------------------- how it mixes with what is below

class BlendPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Opacity and blend"; }
    float height() const override { return 146; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 6> kNames{"Normal", "Screen", "Multiply", "Add", "Darken", "Lighten"};  // as timeline::Blend
        animate(p, rect.cutTop(p.u(Column::kRow)), timeline::property("opacity"));
        rect.cutTop(p.u(8));
        p.chips(rect.cutTop(p.u(34)), kNames, static_cast<int>(clip().look.blend), chips_, [this](int i) { apply([i](Clip& c) { c.look.blend = static_cast<timeline::Blend>(i); }); });
    }

private:
    Scroll chips_;
};

}  // namespace

PanelPtr speed(Desk& desk) { return std::make_unique<SpeedPanel>(desk); }
PanelPtr steady(Desk& desk) { return std::make_unique<SteadyPanel>(desk); }
PanelPtr volume(Desk& desk) { return std::make_unique<VolumePanel>(desk); }
PanelPtr animation(Desk& desk) { return std::make_unique<AnimationPanel>(desk); }
PanelPtr blend(Desk& desk) { return std::make_unique<BlendPanel>(desk); }

}  // namespace kortavo::ui::panels
