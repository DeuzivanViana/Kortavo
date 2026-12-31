#include <array>

#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::SolidBack;
using timeline::SolidSide;

// Makes a body out of a flat layer, and says what is seen from behind.
class SolidPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "3D volume"; }
    float height() const override { return 400; }

    void draw(Painter& p, Rect rect) override {
        const auto& solid = clip().look.solid;
        const bool isThick = solid.depth.isAnimated() || solid.depth.base() > 0;
        Column rows(p, rect, scroll_, length_);
        animate(p, rows, "solid-depth");
        if (isThick) {
            static constexpr std::array<std::string_view, 5> kSides{"Its edge", "Color", "Fade", "Sheets", "Neon"};
            p.label(rows.row(22), "Sides", Font::Small, color::muted);
            p.chips(rows.row(36), kSides, static_cast<int>(solid.side), sides_, [this](int i) { apply([i](Clip& c) { c.look.solid.side = static_cast<SolidSide>(i); }); });
            if (solid.side != SolidSide::Edge) drawColors(p, desk_, rows.row(46), solid.sideColor, sideColors_, [this](Color to) { apply([to](Clip& c) { c.look.solid.sideColor = to; }); });
            animate(p, rows, "solid-taper");
            animate(p, rows, "solid-shade");
        }
        static constexpr std::array<std::string_view, 4> kBacks{"Mirrored", "Not mirrored", "Color", "Empty"};
        p.label(rows.row(22), "From behind", Font::Small, color::muted);
        p.chips(rows.row(36), kBacks, static_cast<int>(solid.back), backs_, [this](int i) { apply([i](Clip& c) { c.look.solid.back = static_cast<SolidBack>(i); }); });
        if (solid.back == SolidBack::Plain) drawColors(p, desk_, rows.row(46), solid.backColor, backColors_, [this](Color to) { apply([to](Clip& c) { c.look.solid.backColor = to; }); });
        // Seen straight from in front, no layer shows how thick it is.
        p.label(rows.row(22), "Turn it", Font::Small, color::muted);
        animate(p, rows, "tilt-y");
        animate(p, rows, "tilt-x");
    }

private:
    Scroll scroll_, sides_, sideColors_, backs_, backColors_;
    float length_ = 0;
};

}  // namespace

PanelPtr solid(Desk& desk) { return std::make_unique<SolidPanel>(desk); }

}  // namespace kortavo::ui::panels
