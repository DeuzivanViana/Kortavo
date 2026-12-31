#include <array>
#include <cmath>
#include <cstdio>

#include "captions/caption_track.h"
#include "edit/operations.h"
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

class SpeedPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Speed"; }
    float height() const override { return 208; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<timeline::MediaContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        const auto& media = *clip().as<timeline::MediaContent>();
        static constexpr std::array<std::string_view, 8> kNames{"0.25x", "0.5x", "0.75x", "1x", "1.5x", "2x", "3x", "4x"};
        static constexpr std::array<double, 8> kSpeeds{0.25, 0.5, 0.75, 1, 1.5, 2, 3, 4};
        const auto known = std::find(kSpeeds.begin(), kSpeeds.end(), media.speed);
        p.chips(rect.cutTop(p.u(34)), kNames, known == kSpeeds.end() ? -1 : static_cast<int>(known - kSpeeds.begin()), chips_, [this](int i) { set(kSpeeds[static_cast<size_t>(i)]); });
        rect.cutTop(p.u(8));
        // Each doubling is the same way on the line.
        char shown[16];
        std::snprintf(shown, sizeof shown, "%.2fx", media.speed);
        studio::Session& session = this->session();
        p.slider(rect.cutTop(p.u(Column::kRow)), "Speed", static_cast<float>(std::log2(media.speed)), {-3, 3, 0},
                 {shown, [](std::string_view typed) {
                      const std::optional<float> times = numberIn(typed);
                      return times && *times > 0 ? std::optional(std::log2(*times)) : std::nullopt;
                  }},
                 [&session](float to) {
                     const double speed = std::round(std::exp2(to) * 20) / 20;
                     session.tweakProject("speed", [&](timeline::Project& project) { edit::setSpeed(project, session.selection(), std::max(speed, 0.1)); });
                 },
                 [&session] { session.release(); });
        toggle(p, rect.cutTop(p.u(Column::kRow)), "Keep the pitch of voices", media.keepPitch, [](Clip& c) {
            auto& m = *c.as<timeline::MediaContent>();
            m.keepPitch = !m.keepPitch;
        });
    }

private:
    void set(double speed) const {
        session().change([&](timeline::Project& project) { edit::setSpeed(project, session().selection(), speed); });
    }

    Scroll chips_;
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
