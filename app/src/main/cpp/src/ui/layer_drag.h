#pragma once

#include <vector>

#include "edit/layer_snapping.h"
#include "render/space.h"
#include "studio/session.h"
#include "ui/painter.h"

namespace kortavo::ui {

// Moves the selected layer with a finger, from where it was when the finger came down: on the preview, or on the pad of
// the Transform panel, where the finger does not cover it. It snaps to the canvas and to the other layers.
class LayerDrag {
public:
    enum class Along { Free, X, Y };

    explicit LayerDrag(studio::Session& session) : session_(session) {}

    // False when the layer is locked; then nothing moves.
    bool begin();
    // `by`: how far the finger went since then, in canvas heights as they are seen.
    void move(Point by, Along along = Along::Free);
    void end();
    // Two fingers move, turn and size it at once. `whole`: the pixels of a canvas height.
    void pinch(const Pinch& pinch, float whole);
    void endPinch();

    // The lines it snapped to.
    void drawGuides(Painter& p, const Rect& movie) const;

private:
    // Only what is drawn has a place.
    const timeline::Clip* layer() const;
    // So far on the canvas from where it was.
    void go(float x, float y);
    void place(float x, float y);
    void show(std::optional<float> across, std::optional<float> down);

    studio::Session& session_;
    bool held_ = true;
    float x_ = 0, y_ = 0, z_ = 0;
    timeline::Carry carry_;              // by what it is pinned to: its own numbers are not its place on the canvas then
    float closeness_ = 1;                // seen through a camera, what is near goes faster than what is far
    std::optional<render::View> view_;   // seen from aside, what follows the finger also goes into the depth
    edit::Extent across_, down_;         // as it is seen
    std::vector<float> uprights_, levels_;
    std::optional<float> upright_, level_;
};

}  // namespace kortavo::ui
