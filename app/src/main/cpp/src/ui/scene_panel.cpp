#include <array>

#include "edit/together.h"
#include "render/frame_plan.h"
#include "ui/key_lane.h"
#include "ui/pad_panel.h"
#include "ui/panels.h"
#include "ui/scene_map.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;

// Where a clip stands in the scene, among the others and the camera.
class ScenePanel final : public PadPanel {
public:
    explicit ScenePanel(Desk& desk) : PadPanel(desk), map_(desk.session()), lane_(desk.session()) {}

    std::string_view title() const override { return "3D space"; }
    float height() const override { return clip().look.transform.onScreen ? 150 : 400; }

    void draw(Painter& p, Rect rect) override {
        if (clip().look.transform.onScreen) {
            p.paragraph(rect.cutTop(p.u(44)), "This one stays on the screen, so it has no place in the scene.", Font::Small, color::muted);
            return p.button(rect.cutTop(p.u(38)), "Put it into the scene", [this] { apply([](Clip& c) { c.look.transform.onScreen = false; }); });
        }
        lane_.draw(p, rect.cutBottom(p.u(KeyLane::kHeight)));
        rect.cutBottom(p.u(4));
        const float gap = p.u(8);
        Rect values = rect.cutBottom(p.u(50));
        const float third = (values.w - 2 * gap) / 3;
        for (const std::string_view id : {"x", "y", "z"}) {
            drawValue(p, values.cutLeft(third), timeline::property(id));
            values.cutLeft(gap);
        }
        rect.cutBottom(p.u(6));
        Rect buttons = rect.cutBottom(p.u(36));
        const float small = p.u(44), width = (buttons.w - small - 2 * gap) / 2;
        p.button(buttons.cutLeft(width), "Face camera", [this] { faceCamera(false); }, ButtonStyle::Plain, Icon::Camera);
        buttons.cutLeft(gap);
        p.button(buttons.cutLeft(width), "Bring here", [this] { faceCamera(true); }, ButtonStyle::Plain, Icon::Enter);
        buttons.cutLeft(gap);
        p.button(buttons, Icon::Reset, "Reset", [this] {
            change([](Clip& c, const edit::Numbers& pose, Micros at) {
                timeline::Transform& t = c.look.transform;
                edit::setTogether(pose, edit::Numbers{&t.x, &t.y, &t.z, &t.rotation, &t.tiltX, &t.tiltY}, std::array<float, 6>{}, at);
            });
        });
        rect.cutBottom(p.u(6));
        map_.draw(p, rect);
    }

private:
    void change(const std::function<void(Clip&, const edit::Numbers& pose, Micros at)>& how) const {
        if (!session().mayMove(clip().id)) return;
        session().pause();
        apply([&](Clip& c) { how(c, edit::poseOf(c), session().localTime(c)); });
    }

    // Turns it to be seen straight; `near`: and puts it where it fills as much of the movie as without depth.
    void faceCamera(bool near) const {
        const render::View view = render::sceneAt(session().project(), session().playhead()).view;
        const render::Turned turned = render::facing(view);
        const render::Vector eye = view.eye(), ahead = view.matrix.undone({0, 0, render::kEye * view.lens});
        change([&](Clip& c, const edit::Numbers& pose, Micros at) {
            timeline::Transform& t = c.look.transform;
            edit::setTogether(pose, edit::Numbers{&t.rotation, &t.tiltX, &t.tiltY}, std::array{turned.rotation, turned.tiltX, turned.tiltY}, at);
            if (near) edit::setTogether(pose, edit::placeOf(c), std::array{eye[0] + ahead[0], eye[1] + ahead[1], eye[2] + ahead[2]}, at);
        });
    }

    SceneMap map_;
    KeyLane lane_;
};

}  // namespace

PanelPtr scene(Desk& desk) { return std::make_unique<ScenePanel>(desk); }

}  // namespace kortavo::ui::panels
