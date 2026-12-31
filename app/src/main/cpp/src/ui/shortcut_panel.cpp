#include "ui/panels.h"
#include "ui/shortcuts.h"

namespace kortavo::ui::panels {
namespace {

// What a mouse does besides clicking.
constexpr std::pair<std::string_view, std::string_view> kMouse[] = {
    {"Wheel", "Through the timeline"},
    {"Shift Wheel", "Through the tracks"},
    {"Ctrl Wheel", "More or less time, or the layer on the preview larger"},
    {"Drag", "Move a clip, or pull its edge"},
    {"Drag beside", "Choose all clips the frame touches"},
    {"Ctrl Click", "Choose one more clip"},
    {"Right Click", "What can be done to a clip"},
    {"Drag a file", "From the library to its place on the timeline"},
    {"Drop files", "Add them to the project"},
};

// All keys, to look them up.
class ShortcutPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Shortcuts"; }
    float height() const override { return 420; }
    bool leavesLayers() const override { return true; }

    void draw(Painter& p, Rect rect) override {
        Column rows(p, rect, scroll_, length_);
        for (const Shortcut& shortcut : ui::shortcuts()) {
            if (!shortcut.keys.empty()) line(p, rows.row(27), shortcut.keys, shortcut.what);
        }
        rows.row(8);
        for (const auto& [keys, what] : kMouse) line(p, rows.row(27), keys, what);
    }

private:
    static void line(Painter& p, Rect row, std::string_view keys, std::string_view what) {
        p.label(row.cutLeft(p.u(92)), keys, Font::Small, color::accent);
        p.label(row, what, Font::Small);
    }

    Scroll scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr shortcuts(Desk& desk) { return std::make_unique<ShortcutPanel>(desk); }

}  // namespace kortavo::ui::panels
