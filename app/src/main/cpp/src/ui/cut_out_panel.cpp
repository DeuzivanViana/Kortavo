#include <array>

#include "studio/cutting_out.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using engine::CutOutDetail;
using timeline::Clip;

// Takes away what is behind people, without a green screen.
class CutOutPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Remove background"; }
    float height() const override { return isReady() ? 316 : 262; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<timeline::MediaContent>() != nullptr; }
    render::Inspection inspection() const override { return {clip().id, isReady() && showsMatte_ ? render::Inspection::Kind::Matte : render::Inspection::Kind::None}; }

    void draw(Painter& p, Rect rect) override {
        if (!isReady()) return drawStart(p, rect);
        toggle(p, rect.cutTop(p.u(Column::kRow)), "Cut the people out", true, [](Clip& c) { c.look.cutOut.on = false; });
        static constexpr std::array<std::string_view, 2> kStays{"Keep the people", "Keep the background"};
        p.chips(rect.cutTop(p.u(32)), kStays, clip().look.cutOut.inverted ? 1 : 0, stays_, [this](int i) { apply([i](Clip& c) { c.look.cutOut.inverted = i == 1; }); });
        rect.cutTop(p.u(6));
        Column rows(p, rect, scroll_, length_);
        animate(p, rows, "cut-shrink");
        animate(p, rows, "cut-feather");
        p.toggle(rows.row(), "Show the matte", showsMatte_, [this] { showsMatte_ = !showsMatte_; });
        p.button(rows.row(44), "Look again, for finer edges", [this] { cut(CutOutDetail::Fine, true); });
    }

private:
    bool isReady() const { return clip().look.cutOut.on && studio::peopleKnown(session().project(), clip()); }
    void cut(CutOutDetail detail, bool anew = false) const { studio::cutPeopleOut(session(), host().worker(), detail, anew); }

    void drawStart(Painter& p, Rect rect) {
        if (studio::peopleKnown(session().project(), clip())) {
            toggle(p, rect.cutTop(p.u(Column::kRow)), "Cut the people out", false, [](Clip& c) { c.look.cutOut.on = true; });
            return;
        }
        p.button(rect.cutTop(p.u(44)), "Cut the people out", [this] { cut(CutOutDetail::Fast); }, ButtonStyle::Accent, Icon::Person);
        rect.cutTop(p.u(8));
        p.button(rect.cutTop(p.u(44)), "With finer edges, slower", [this] { cut(CutOutDetail::Fine); });
        rect.cutTop(p.u(10));
        const bool isPartly = clip().look.cutOut.on;
        p.paragraph(rect, isPartly ? "A part of this clip was not looked at yet, and shows its background."
                                   : "Finds the people in every picture, on the phone itself, and takes away what is behind them. No green screen is needed. It takes a while for a long clip.",
                    Font::Small, color::muted);
    }

    bool showsMatte_ = false;
    Scroll stays_, scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr cutOut(Desk& desk) { return std::make_unique<CutOutPanel>(desk); }

}  // namespace kortavo::ui::panels
