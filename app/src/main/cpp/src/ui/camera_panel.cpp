#include <array>
#include <cmath>
#include <utility>

#include "edit/camera_moves.h"
#include "edit/together.h"
#include "render/space.h"
#include "ui/key_lane.h"
#include "ui/pad_panel.h"
#include "ui/panels.h"
#include "ui/scene_map.h"

namespace kortavo::ui::panels {
namespace {

using render::Vector;
using timeline::CameraContent;
using timeline::Clip;

constexpr float kFlight = 0.01f;     // canvas heights for a unit the finger goes on a pad
constexpr float kLookPerUnit = 0.4f;  // degrees
constexpr float kLookAcross = 60;     // degrees, for a finger that goes over the whole height of the movie
constexpr float kFurthest = 10;       // canvas heights, as in timeline/properties.cpp
constexpr float kStraightUp = 89;
constexpr std::array<Color, 3> kAxisInks{Color::fromHex(0xE5645C), Color::fromHex(0x7DBB62), Color::fromHex(0x5E9BE8)};

// Around the place the arm of the camera holds on to.
constexpr std::array<PadWay, 5> kArmWays{{{PadWay::Kind::Tilt, "Orbit", "Drag to go around", {"orbit-y", "orbit-x"}, 180},
                                          {PadWay::Kind::Move, "Move", "Drag to move", {"camera-x", "camera-y"}},
                                          {PadWay::Kind::Slide, "Forward", "Drag up to go in", {"camera-z", ""}, 3},
                                          {PadWay::Kind::Size, "Zoom", "Drag right to zoom in", {"lens", ""}},
                                          {PadWay::Kind::Turn, "Roll", "Drag around the middle", {"roll", ""}}}};

class CameraPanel final : public PadPanel {
public:
    explicit CameraPanel(Desk& desk) : PadPanel(desk), map_(desk.session()), lane_(desk) {}

    std::string_view title() const override { return "Camera"; }
    float height() const override { return tab_ == Tab::Fly || tab_ == Tab::Map ? 384 : 306; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<CameraContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 7> kTabs{"Fly", "Map", "Orbit", "Moves", "Focus", "Fog", "Light"};  // as Tab
        p.chips(rect.cutTop(p.u(34)), kTabs, static_cast<int>(tab_), tabs_, [this](int i) {
            tab_ = static_cast<Tab>(i);
            rows_ = {};
        });
        rect.cutTop(p.u(6));
        switch (tab_) {
            case Tab::Fly: return drawFlight(p, rect);
            case Tab::Map:
                lane_.draw(p, rect.cutBottom(p.u(KeyLane::kHeight)));
                rect.cutBottom(p.u(4));
                return map_.draw(p, rect);
            case Tab::Orbit: return drawPadLayout(p, rect, kArmWays);
            case Tab::Moves: return drawMoves(p, rect);
            case Tab::Focus: return drawNumbers(p, rect, {"soften", "focus", "lens"});
            case Tab::Fog: return drawNumbers(p, rect, {"fog"});
            case Tab::Light: return drawNumbers(p, rect, {"light-turn", "light-height", "ambience"});
        }
    }

    // While it flies, a finger on the movie looks around, and two go along where one looks.
    void drawOver(Painter& p, const Rect& movie) override {
        PadPanel::drawOver(p, movie);
        if (tab_ != Tab::Fly) return;
        p.onDrag(movie, flight([this, whole = movie.h](Point step) { look(-step.x / whole * kLookAcross, step.y / whole * kLookAcross); }));
        p.touch.onPinch(movie, {.move = [this, whole = movie.h, begun = false](const Pinch& pinch) mutable {
                                    if (!std::exchange(begun, true)) begin();
                                    fly({(pinch.from.x - pinch.to.x) / whole, (pinch.from.y - pinch.to.y) / whole, std::log2(std::max(pinch.scale, 0.01f))}, true);
                                },
                                .end = [this] { end(); }});
    }

private:
    enum class Tab { Fly, Map, Orbit, Moves, Focus, Fog, Light };
    enum class Along { Free, X, Y, Z };

    void drawNumbers(Painter& p, const Rect& rect, std::initializer_list<std::string_view> ids) {
        Column rows(p, rect, rows_, length_);
        for (const std::string_view id : ids) animate(p, rows, id);
        if (tab_ == Tab::Fog) drawColors(p, desk_, rows.row(44), clip().as<CameraContent>()->fogColor, colors_, [this](Color to) { apply([to](Clip& c) { c.as<CameraContent>()->fogColor = to; }); });
    }

    // ---------------------------------------------------------------- flying

    void drawFlight(Painter& p, Rect rect) {
        lane_.draw(p, rect.cutBottom(p.u(KeyLane::kHeight)));
        rect.cutBottom(p.u(4));
        Rect values = rect.cutBottom(p.u(50));
        const float gap = p.u(8), third = (values.w - 2 * gap) / 3;
        for (const std::string_view id : {"camera-x", "camera-y", "camera-depth"}) {
            drawValue(p, values.cutLeft(third), timeline::property(id));
            values.cutLeft(gap);
        }
        rect.cutBottom(p.u(4));
        const Rect directions = rect.cutTop(p.u(30));
        rect.cutTop(p.u(6));

        const float lift = p.u(48), side = (rect.w - lift - 2 * gap) / 2;
        const Rect move = rect.cutLeft(side);
        rect.cutLeft(gap);
        const Rect up = rect.cutLeft(lift);
        rect.cutLeft(gap);
        drawPad(p, move, along_ == Along::Free ? "Fly" : along_ == Along::X ? "Only X" : along_ == Along::Y ? "Only Y" : "Only Z", [this](Point units) { fly(wayOf(units), ownAxes_); });
        drawPad(p, up, "Lift", [this](Point units) { fly({0, units.y * kFlight, 0}, ownAxes_); });
        drawPad(p, rect, "Look", [this](Point units) { look(units.x * kLookPerUnit, -units.y * kLookPerUnit); });
        drawAxes(p, move);
        drawDirections(p, directions);
    }

    void drawDirections(Painter& p, Rect rect) {
        static constexpr std::array<std::string_view, 4> kNames{"Free", "X", "Y", "Z"};  // as Along
        const float gap = p.u(6);
        p.chip(rect.cutRight(p.u(124)), ownAxes_ ? "Camera axes" : "World axes", ownAxes_, [this] { ownAxes_ = !ownAxes_; });
        const float width = (rect.w - 4 * gap) / 4;
        for (size_t i = 0; i < kNames.size(); i++) {
            p.chip(rect.cutLeft(width), kNames[i], along_ == static_cast<Along>(i), [this, i] { along_ = static_cast<Along>(i); });
            rect.cutLeft(gap);
        }
    }

    void drawPad(Painter& p, const Rect& rect, std::string_view name, const std::function<void(Point units)>& move) {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        const Point middle = rect.center();
        const float reach = std::min(rect.w, rect.h) * 0.3f;
        p.canvas.line({middle.x, middle.y - reach}, {middle.x, middle.y + reach}, color::line, p.u(1.4f));
        if (rect.w > p.u(60)) p.canvas.line({middle.x - reach, middle.y}, {middle.x + reach, middle.y}, color::line, p.u(1.4f));
        const float side = p.u(14);
        p.canvas.fill({middle.x - side / 2, middle.y - side / 2, side, side}, color::accent, side / 2);
        p.label({rect.x, rect.bottom() - p.u(20), rect.w, p.u(16)}, name, Font::Small, color::muted, Side::Center);
        p.onDrag(rect, flight([move, unit = p.view.unit](Point step) { move({step.x / unit, step.y / unit}); }));
    }

    // The directions of the world as the camera sees them now.
    void drawAxes(Painter& p, const Rect& rect) const {
        constexpr std::array<std::string_view, 3> kNames{"X", "Y", "Z"};
        const render::View view = render::viewAt(*clip().as<CameraContent>(), local());
        const Point middle{rect.x + p.u(28), rect.y + p.u(28)};
        for (size_t i = 0; i < 3; i++) {
            Vector axis{};
            axis[i] = 1;
            const Vector seen = view.matrix.direction(axis);
            const Point end{middle.x + seen[0] * p.u(16), middle.y + seen[1] * p.u(16)};
            const bool isOn = along_ == Along::Free || static_cast<size_t>(along_) == i + 1;
            p.canvas.line(middle, end, kAxisInks[i].withAlpha(isOn ? 1 : 0.3f), p.u(2));
            p.label(Rect{end.x + seen[0] * p.u(7), end.y + seen[1] * p.u(7), 0, 0}.inset(-p.u(7), -p.u(7)), kNames[i], Font::Small, kAxisInks[i].withAlpha(isOn ? 1 : 0.3f), Side::Center);
        }
    }

    Vector wayOf(Point units) const {
        const float across = units.x * kFlight, down = units.y * kFlight;
        switch (along_) {
            case Along::X: return {across, 0, 0};
            case Along::Y: return {0, down, 0};
            case Along::Z: return {0, 0, -down};
            case Along::Free: break;
        }
        return {across, 0, -down};
    }

    // A finger that moves the camera, while others move it in their own ways: `move` gets how far it went since the last
    // call, so that what they do adds up.
    Drag flight(std::function<void(Point step)> move) {
        return {.begin = [this](Point) { begin(); },
                .move = [move = std::move(move), before = Point{}](Point, Point delta) mutable {
                    move({delta.x - before.x, delta.y - before.y});
                    before = delta;
                },
                .end = [this](Point) { end(); },
                .goesAlong = true};
    }

    void begin() {
        session().pause();
        session().mayMove(session().selection());  // tells when it is locked
        if (pilots_++ > 0 || session().selected() == nullptr) return;
        Clip still = clip();
        for (timeline::Animated* number : edit::poseOf(still)) *number = number->at(local());
        if (const auto* camera = still.as<CameraContent>()) flown_ = *camera;
    }

    // All that the fingers do until the last of them is gone is one step to undo.
    void end() {
        if (--pilots_ == 0) session().release();
    }

    // `own`: the way counts as the camera looks, not as the scene lies.
    void fly(const Vector& way, bool own) {
        CameraContent seen = flown_;
        seen.lookX = tilt();
        seen.lookY = turn();
        const Vector there = own ? render::viewAt(seen, 0).matrix.undone(way) : way;
        flown_.x = flown_.x.base() + there[0];
        flown_.y = flown_.y.base() + there[1];
        flown_.depth = flown_.depth.base() + there[2];
        change([&](CameraContent& camera, const edit::Numbers& pose, Micros at) {
            const std::array to{within(flown_.x.base()), within(flown_.y.base()), within(flown_.depth.base())};
            edit::setTogether(pose, edit::Numbers{&camera.x, &camera.y, &camera.depth}, to, at);
        });
    }

    void look(float aside, float up) {
        flown_.lookX = flown_.lookX.base() + up;
        flown_.lookY = flown_.lookY.base() + aside;
        change([&](CameraContent& camera, const edit::Numbers& pose, Micros at) {
            edit::setTogether(pose, edit::Numbers{&camera.lookX, &camera.lookY}, std::array{tilt(), turn()}, at);
        });
    }

    float tilt() const { return std::clamp(flown_.lookX.base(), -kStraightUp, kStraightUp); }
    float turn() const { return std::clamp(flown_.lookY.base(), -180.0f, 180.0f); }
    static float within(float place) { return std::clamp(place, -kFurthest, kFurthest); }

    void change(const std::function<void(CameraContent&, const edit::Numbers& pose, Micros at)>& how) const {
        if (session().project().isLocked(session().selection())) return;
        session().tweak("fly", [&](Clip& changed, Micros at) {
            if (auto* camera = changed.as<CameraContent>()) how(*camera, edit::poseOf(changed), at);
        });
    }

    // ---------------------------------------------------------------- ready ways

    void drawMoves(Painter& p, Rect rect) {
        p.button(rect.cutBottom(p.u(38)), "Stand still", [this] { apply([](Clip& c) {
            const Color fog = c.as<CameraContent>()->fogColor;
            c.content = CameraContent{.fogColor = fog};
        }); }, ButtonStyle::Plain, Icon::Reset);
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

    Tab tab_ = Tab::Fly;
    Along along_ = Along::Free;
    bool ownAxes_ = true;
    SceneMap map_;
    KeyLane lane_;
    Scroll tabs_, rows_, colors_;
    float length_ = 0;
    // While fingers move the camera: how many, and where it is by now, without keyframes and beyond any limit. Read back from
    // its keyframes it would come out a little different each time, beside one of them.
    int pilots_ = 0;
    CameraContent flown_;
};

}  // namespace

PanelPtr camera(Desk& desk) { return std::make_unique<CameraPanel>(desk); }

}  // namespace kortavo::ui::panels
