#include <array>

#include "ui/pad_panel.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;

constexpr std::array<PadWay, 5> kWays{{{PadWay::Kind::Move, "Move", "Drag to move", {"x", "y"}},
                                       {PadWay::Kind::Size, "Size", "Drag right to enlarge", {"scale", ""}},
                                       {PadWay::Kind::Turn, "Turn", "Drag around the middle", {"rotation", ""}},
                                       {PadWay::Kind::Tilt, "Tilt", "Drag to tilt", {"tilt-y", "tilt-x"}, 180},
                                       {PadWay::Kind::Slide, "Depth", "Drag up to push it away", {"z", ""}, 3}}};

// Where the clip is, how large and how turned. On sliders, or by dragging in an area; the user's choice is remembered.
class TransformPanel final : public PadPanel {
public:
    using PadPanel::PadPanel;

    std::string_view title() const override { return "Transform"; }
    float height() const override { return usesPad() ? 306 : 268; }

    void draw(Painter& p, Rect rect) override {
        drawButtons(p, rect.cutBottom(p.u(38)));
        rect.cutBottom(p.u(6));
        if (usesPad()) return drawPadLayout(p, rect, kWays);
        Column rows(p, rect, scroll_, length_);
        for (const std::string_view id : {"scale", "rotation", "x", "y", "z", "opacity", "tilt-x", "tilt-y", "blur"}) animate(p, rows, id);
        toggle(p, rows.row(), "Stays on the screen when a camera moves", clip().look.transform.onScreen, [](Clip& c) { c.look.transform.onScreen = !c.look.transform.onScreen; });
    }

private:
    bool usesPad() const { return session().tools().preferences.get().transformPad; }

    void drawButtons(Painter& p, Rect rect) {
        const Rect layout = rect.cutLeft(p.u(44));
        p.canvas.fill(layout, color::raised, p.u(radius::medium));
        p.iconButton(layout, usesPad() ? Icon::Sliders : Icon::Pad, [this] {
            session().tools().preferences.change([](storage::Preferences& to) { to.transformPad = !to.transformPad; });
        }, color::accent);
        const float gap = p.u(8), width = (rect.w - 4 * gap) / 4;
        const auto button = [&](std::string_view text, const std::function<void(Clip&)>& change) {
            rect.cutLeft(gap);
            p.button(rect.cutLeft(width), text, [this, change] { apply(change); });
        };
        button("Center", [at = local()](Clip& c) {
            c.look.transform.x.set(at, 0);
            c.look.transform.y.set(at, 0);
        });
        button("Mirror", [](Clip& c) { c.look.transform.flipX = !c.look.transform.flipX; });
        button("Flip", [](Clip& c) { c.look.transform.flipY = !c.look.transform.flipY; });
        button("Reset", [](Clip& c) { c.look.transform = {}; });
    }

    Scroll scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr transform(Desk& desk) { return std::make_unique<TransformPanel>(desk); }

}  // namespace kortavo::ui::panels
