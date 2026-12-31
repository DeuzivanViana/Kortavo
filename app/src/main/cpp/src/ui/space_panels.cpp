#include "edit/operations.h"
#include "model/forms.h"
#include "ui/panels.h"
#include "ui/tool_bar.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::ModelContent;

constexpr Micros kNewClip = 5 * kSecond;
constexpr Color kNewColor = Color::fromHex(0xF2B155);
constexpr float kTurnBack = -20, kTurnAside = 30;  // so that one sees at once that it has a body

// ---------------------------------------------------------------- choosing a body

class BodiesPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "3D"; }
    float height() const override { return 290; }

    void draw(Painter& p, Rect rect) override {
        p.button(rect.cutTop(p.u(38)), "Open a 3D file (GLB, glTF, OBJ, STL, ZIP)", [this] { addBodies(desk_); }, ButtonStyle::Plain, Icon::Import);
        rect.cutTop(p.u(8));
        drawTiles(p, rect, host().samples(), engine::SampleKind::Body, tilesOf(model::forms()), "-", false, scroll_, [this](const std::string& id) {
            timeline::ClipId added = timeline::ClipId::None;
            session().change([&](timeline::Project& project) {
                added = edit::addClip(project, ModelContent{.form = id, .color = kNewColor}, session().playhead(), kNewClip);
                project.clip(added)->look.transform.tiltX = kTurnBack;
                project.clip(added)->look.transform.tiltY = kTurnAside;
            });
            session().select(added);
            desk_.closePanel();  // closed first: to go back and tap another would add a second one
            desk_.open(body(desk_));
        });
    }

private:
    Scroll scroll_;
};

// ---------------------------------------------------------------- everything about one

class BodyPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Body"; }
    float height() const override { return 300; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<ModelContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        const auto& content = *clip().as<ModelContent>();
        // A file keeps its own form.
        if (!content.form.empty()) {
            std::vector<std::string_view> names;
            int now = 0;
            for (const model::FormEntry& entry : model::forms()) {
                if (entry.id == content.form) now = static_cast<int>(names.size());
                names.push_back(entry.label);
            }
            p.chips(rect.cutTop(p.u(34)), names, now, forms_, [this](int i) { apply([i](Clip& c) { c.as<ModelContent>()->form = model::forms()[static_cast<size_t>(i)].id; }); });
            rect.cutTop(p.u(4));
        }
        Column rows(p, rect, rows_, length_);
        drawColors(p, desk_, rows.row(44), content.color, colors_, [this](Color to) { apply([to](Clip& c) { c.as<ModelContent>()->color = to; }); });
        Rect buttons = rows.row(46).inset(0, p.u(3));
        const float half = (buttons.w - p.u(8)) / 2;
        if (content.picture == timeline::AssetId::None) p.button(buttons.cutLeft(half), "Picture on it", [this] { dressBody(desk_); }, ButtonStyle::Plain, Icon::Picture);
        else p.button(buttons.cutLeft(half), "Without picture", [this] { apply([](Clip& c) { c.as<ModelContent>()->picture = timeline::AssetId::None; }); }, ButtonStyle::Plain, Icon::Picture);
        p.button(buttons.cutRight(half), "Let it turn", [this] { turn(); }, ButtonStyle::Plain, Icon::Replace);
        for (const std::string_view id : {"scale", "model-width", "model-height", "model-depth", "tilt-y", "tilt-x", "rotation", "z", "shine", "opacity"}) animate(p, rows, id);
    }

private:
    void turn() {
        apply([](Clip& c) {
            timeline::Animated& around = c.look.transform.tiltY;
            around = -180.0f;
            around.addKey({0, -180, timeline::easingNamed("linear")});
            around.addKey({c.duration, 180, timeline::easingNamed("linear")});
        });
        session().seek(clip().start);
        session().play();
    }

    Scroll forms_, colors_, rows_;
    float length_ = 0;
};

}  // namespace

PanelPtr bodies(Desk& desk) { return std::make_unique<BodiesPanel>(desk); }
PanelPtr body(Desk& desk) { return std::make_unique<BodyPanel>(desk); }

}  // namespace kortavo::ui::panels
