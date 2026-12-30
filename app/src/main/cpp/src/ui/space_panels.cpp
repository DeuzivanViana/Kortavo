#include <array>

#include "edit/camera_moves.h"
#include "edit/operations.h"
#include "model/forms.h"
#include "ui/pad_panel.h"
#include "ui/panels.h"
#include "ui/tool_bar.h"

namespace kortavo::ui::panels {
namespace {

using timeline::CameraContent;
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
        p.button(rect.cutTop(p.u(38)), "Open a 3D file (GLB, OBJ, STL)", [this] { addBodies(desk_); }, ButtonStyle::Plain, Icon::Import);
        rect.cutTop(p.u(8));
        drawTiles(p, rect, host().samples(), engine::SampleKind::Body, tilesOf(model::forms()), "-", false, scroll_, [this](const std::string& id) {
            timeline::ClipId added = timeline::ClipId::None;
            session().change([&](timeline::Project& project) {
                added = edit::addClip(project, ModelContent{.form = id, .color = kNewColor}, session().playhead(), kNewClip);
                project.clip(added)->look.transform.tiltX = kTurnBack;
                project.clip(added)->look.transform.tiltY = kTurnAside;
            });
            session().select(added);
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
        drawColors(p, rows.row(44), content.color, colors_, [this](Color to) { apply([to](Clip& c) { c.as<ModelContent>()->color = to; }); });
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

// ---------------------------------------------------------------- the camera

constexpr std::array<PadWay, 5> kCameraWays{{{PadWay::Kind::Tilt, "Orbit", "Drag to go around", {"orbit-y", "orbit-x"}, 180},
                                             {PadWay::Kind::Move, "Move", "Drag to look elsewhere", {"camera-x", "camera-y"}},
                                             {PadWay::Kind::Slide, "Forward", "Drag up to go in", {"camera-z", ""}, 3},
                                             {PadWay::Kind::Size, "Zoom", "Drag right to zoom in", {"lens", ""}},
                                             {PadWay::Kind::Turn, "Roll", "Drag around the middle", {"roll", ""}}}};

class CameraPanel final : public PadPanel {
public:
    using PadPanel::PadPanel;

    std::string_view title() const override { return "Camera"; }
    float height() const override { return 306; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<CameraContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 5> kTabs{"Place", "Moves", "Focus", "Fog", "Light"};
        p.chips(rect.cutTop(p.u(34)), kTabs, tab_, tabs_, [this](int i) {
            tab_ = i;
            rows_ = {};
        });
        rect.cutTop(p.u(6));
        if (tab_ == 0) return drawPadLayout(p, rect, kCameraWays);
        if (tab_ == 1) return drawMoves(p, rect);
        Column rows(p, rect, rows_, length_);
        const auto all = [&](std::initializer_list<std::string_view> ids) {
            for (const std::string_view id : ids) animate(p, rows, id);
        };
        if (tab_ == 2) all({"soften", "focus", "lens"});
        if (tab_ == 3) {
            all({"fog"});
            drawColors(p, rows.row(44), clip().as<CameraContent>()->fogColor, colors_, [this](Color to) { apply([to](Clip& c) { c.as<CameraContent>()->fogColor = to; }); });
        }
        if (tab_ == 4) all({"light-turn", "light-height", "ambience"});
    }

private:
    void drawMoves(Painter& p, Rect rect) {
        p.button(rect.cutBottom(p.u(38)), "Stand still", [this] { apply([](Clip& c) {
            const Color fog = c.as<CameraContent>()->fogColor;
            c.content = CameraContent{.fogColor = fog};
        }); });
        rect.cutBottom(p.u(6));
        Column rows(p, rect, rows_, length_);
        const std::span<const edit::CameraMove> moves = edit::cameraMoves();
        for (size_t i = 0; i < moves.size(); i += 2) {
            Rect row = rows.row(46).inset(0, p.u(3));
            const float half = (row.w - p.u(8)) / 2;
            for (size_t j = i; j < std::min(i + 2, moves.size()); j++) {
                p.button(j == i ? row.cutLeft(half) : row.cutRight(half), moves[j].label, [this, move = moves[j].apply] {
                    apply([move](Clip& c) { move(*c.as<CameraContent>(), c.duration); });
                    session().seek(clip().start);
                    session().play();
                });
            }
        }
    }

    int tab_ = 0;
    Scroll tabs_, rows_, colors_;
    float length_ = 0;
};

}  // namespace

PanelPtr bodies(Desk& desk) { return std::make_unique<BodiesPanel>(desk); }
PanelPtr body(Desk& desk) { return std::make_unique<BodyPanel>(desk); }
PanelPtr camera(Desk& desk) { return std::make_unique<CameraPanel>(desk); }

}  // namespace kortavo::ui::panels
