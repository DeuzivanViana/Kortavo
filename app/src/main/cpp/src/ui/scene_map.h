#pragma once

#include <optional>
#include <vector>

#include "render/frame_plan.h"
#include "studio/session.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The scene from outside, without perspective: the layers, the camera with what it sees, and the way it goes. A finger
// moves what it takes along the two directions of the side one looks from, and bends the way by the handles of a keyframe.
class SceneMap {
public:
    explicit SceneMap(studio::Session& session) : session_(session) {}

    void draw(Painter& p, Rect rect);

private:
    enum class Side { Above, Aside, Front };
    enum class Part { Camera, Aim, Layer, In, Out };
    struct Handle {
        Part part;
        timeline::ClipId clip;
        render::Vector place;  // of In and Out: how far they are from their keyframe
        Point at;              // on the map
    };
    struct Window {
        Point middle;     // of the map, in the scene
        float scale = 1;  // pixels for a canvas height
    };

    Point flat(const render::Vector& place) const;  // as this side shows it
    render::Vector deep(Point way) const;           // a way on the map, in the scene
    Point toScreen(const render::Vector& place) const;
    Window fitted(const Rect& rect, const std::vector<render::Vector>& all) const;
    // Where the clip is all along its time; empty when it stays.
    std::vector<render::Vector> wayOf(const timeline::Clip& clip) const;

    void drawTabs(Painter& p, Rect rect);
    void drawGrid(Painter& p) const;
    void drawWay(Painter& p, const std::vector<render::Vector>& way) const;
    // The keyframes of the way, to tap; and the handles of the one at the playhead.
    void drawMoments(Painter& p, const timeline::Clip& clip, std::vector<Handle>& handles);
    void drawStand(Painter& p, const render::Stand& stand) const;
    void drawCamera(Painter& p, const render::Scene& scene) const;
    void noteTouches(Painter& p, std::vector<Handle> handles);
    void move(const Handle& handle, const render::Vector& way) const;

    studio::Session& session_;
    Side side_ = Side::Above;
    Rect map_;
    Window window_;
    bool fits_ = true;  // follows what there is, until the user moves the map
    // While a finger moves.
    std::optional<Handle> held_;
    bool refused_ = false;
    Point start_;
};

}  // namespace kortavo::ui
