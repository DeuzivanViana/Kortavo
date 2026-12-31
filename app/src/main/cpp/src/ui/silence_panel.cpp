#include <algorithm>
#include <array>
#include <cstdio>

#include "studio/silence.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using studio::SilenceRule;
using timeline::ClipId;

std::string secondsText(float seconds) {
    char text[16];
    std::snprintf(text, sizeof text, "%.2f s", seconds);
    return text;
}

// Which silences are cut out of the clip `only`, or without one out of the main track. What was chosen stays for the next time.
class SilencePanel final : public Panel {
public:
    SilencePanel(Desk& desk, ClipId only) : Panel(desk), only_(only) {
        const storage::Preferences& kept = host().tools().preferences.get();
        rule_ = {kept.silenceShortest, kept.silenceAir};
    }

    std::string_view title() const override { return "Cut silences"; }
    float height() const override { return 232; }
    bool isAboutClip() const override { return only_ != ClipId::None; }
    bool stillFits() const override { return only_ == ClipId::None || (session().selection() == only_ && session().selected() != nullptr); }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 4> kNames{"Long", "Normal", "Short", "Very short"};
        static constexpr std::array<SilenceRule, 4> kReady{{{1.5f, 0.2f}, {}, {0.4f, 0.1f}, {0.2f, 0.05f}}};
        const auto known = std::find(kReady.begin(), kReady.end(), rule_);
        p.chips(rect.cutTop(p.u(34)), kNames, known == kReady.end() ? -1 : static_cast<int>(known - kReady.begin()), chips_, [this](int i) {
            rule_ = kReady[static_cast<size_t>(i)];
            keep();
        });
        rect.cutTop(p.u(8));
        tune(p, rect.cutTop(p.u(Column::kRow)), "Shortest", &SilenceRule::shortest, {SilenceRule::kLeast, SilenceRule::kMost, SilenceRule::kLeast});
        tune(p, rect.cutTop(p.u(Column::kRow)), "Margin", &SilenceRule::air, {0, SilenceRule::kMostAir, 0});
        rect.cutTop(p.u(8));
        p.button(rect.cutTop(p.u(42)), "Cut them out", [this] { cut(); }, ButtonStyle::Accent, Icon::Split);
    }

private:
    void tune(Painter& p, const Rect& rect, std::string_view name, float SilenceRule::* part, const SliderRange& range) {
        p.slider(rect, name, rule_.*part, range, secondsText(rule_.*part), [this, part](float to) { rule_.*part = to; }, [this] { keep(); });
    }

    void keep() {
        host().tools().preferences.change([this](storage::Preferences& to) {
            to.silenceShortest = rule_.shortest;
            to.silenceAir = rule_.air;
        });
    }

    void cut() {
        studio::cutSilences(session(), host().worker(), rule_, only_);
        desk_.closePanel();  // the timeline shows what is left
    }

    ClipId only_;
    SilenceRule rule_;
    Scroll chips_;
};

}  // namespace

PanelPtr silences(Desk& desk) { return std::make_unique<SilencePanel>(desk, ClipId::None); }
PanelPtr clipSilences(Desk& desk) { return std::make_unique<SilencePanel>(desk, desk.session().selection()); }

}  // namespace kortavo::ui::panels
