#include "ui/layer_drag.h"

#include <array>
#include <cmath>

#include "edit/together.h"
#include "timeline/slant.h"

namespace kortavo::ui {
namespace {

constexpr float kReach = 0.014f;      // canvas heights
constexpr float kNothing = 0.00001f;  // what is left of a place after adding and taking away
constexpr float kSmallest = 0.05f, kLargest = 12, kStickTurn = 3;

}  // namespace

const timeline::Clip* LayerDrag::layer() const {
    const timeline::Clip* clip = session_.selected();
    const bool isLayer = clip != nullptr && clip->as<timeline::EffectContent>() == nullptr && clip->as<timeline::CameraContent>() == nullptr;
    return isLayer ? clip : nullptr;
}

bool LayerDrag::begin() {
    session_.pause();
    show({}, {});
    const timeline::Clip* clip = layer();
    held_ = clip == nullptr || !session_.mayMove(clip->id);
    if (held_) return false;
    const Micros local = session_.localTime(*clip);
    const timeline::Transform& t = clip->look.transform;
    x_ = t.x.at(local);
    y_ = t.y.at(local);
    z_ = t.z.at(local);
    carry_ = render::carryAt(session_.project(), *clip, session_.playhead());
    closeness_ = 1;
    across_ = {x_, 0};
    down_ = {y_, 0};
    std::vector<edit::Extent> columns, rows;
    for (const render::Outline& outline : session_.stage().outlines()) {
        const auto [halfWidth, halfHeight] = timeline::reachOf(outline.width, outline.height, outline.slant, outline.rotation);
        if (outline.clip == clip->id) {
            closeness_ = std::max(outline.closeness, 0.05f);
            across_ = {outline.x, halfWidth};
            down_ = {outline.y, halfHeight};
        } else {
            columns.push_back({outline.x, halfWidth});
            rows.push_back({outline.y, halfHeight});
        }
    }
    const storage::Preferences& wanted = session_.tools().preferences.get();
    uprights_.clear();
    levels_.clear();
    if (wanted.layerSnapping) {
        uprights_ = edit::linesFor(session_.project().canvas.aspect(), columns, wanted.thirds);
        levels_ = edit::linesFor(1, rows, wanted.thirds);
    }
    view_.reset();
    if (!t.onScreen) view_ = render::sceneAt(session_.project(), session_.playhead()).view;
    return true;
}

void LayerDrag::move(Point by, Along along) {
    const timeline::Clip* clip = layer();
    if (held_ || clip == nullptr) return;
    if (view_ && view_->isTurned()) {
        const Point way{by.x / closeness_, by.y / closeness_};
        // Along an axis of the scene it goes as far as the finger does, however the camera stands.
        if (along != Along::Free) return along == Along::X ? go(way.x, 0) : go(0, way.y);
        const render::Vector to = view_->matrix.undone({way.x, way.y, 0});
        const timeline::Carry::Place own = carry_.undone(to[0], to[1]);
        return session_.drag([&, id = clip->id](timeline::Project& project) {
            timeline::Clip& changed = *project.clip(id);
            const edit::Numbers numbers = edit::placeOf(changed);
            edit::setTogether(numbers, numbers, std::array{x_ + own.x, y_ + own.y, z_ + to[2]}, session_.localTime(changed));
            return Status::success();
        });
    }
    if (along == Along::X) by.y = 0;
    if (along == Along::Y) by.x = 0;
    const edit::Snap across = along == Along::Y ? edit::Snap{} : edit::snapped({across_.middle + by.x, across_.half}, uprights_, kReach);
    const edit::Snap down = along == Along::X ? edit::Snap{} : edit::snapped({down_.middle + by.y, down_.half}, levels_, kReach);
    show(across.line, down.line);
    go((by.x + across.by) / closeness_, (by.y + down.by) / closeness_);
}

void LayerDrag::go(float x, float y) {
    const auto [ownX, ownY] = carry_.undone(x, y);
    place(x_ + ownX, y_ + ownY);
}

void LayerDrag::place(float x, float y) {
    const auto clean = [](float value) { return std::fabs(value) < kNothing ? 0 : value; };
    session_.drag([&, id = session_.selection()](timeline::Project& project) {
        timeline::Clip& clip = *project.clip(id);
        const Micros local = session_.localTime(clip);
        clip.look.transform.x.set(local, clean(x));
        clip.look.transform.y.set(local, clean(y));
        return Status::success();
    });
}

void LayerDrag::end() {
    show({}, {});
    session_.release();
}

void LayerDrag::show(std::optional<float> across, std::optional<float> down) {
    if ((across && across != upright_) || (down && down != level_)) session_.tools().tick();
    upright_ = across;
    level_ = down;
}

void LayerDrag::pinch(const Pinch& pinch, float whole) {
    if (layer() == nullptr || session_.project().isLocked(session_.selection())) return;
    const auto way = render::carryAt(session_.project(), *layer(), session_.playhead()).undone((pinch.to.x - pinch.from.x) / whole, (pinch.to.y - pinch.from.y) / whole);
    session_.tweak("pinch", [&](timeline::Clip& clip, Micros local) {
        timeline::Transform& t = clip.look.transform;
        t.scale.set(local, std::clamp(t.scale.at(local) * pinch.scale, kSmallest, kLargest));
        t.rotation.set(local, t.rotation.at(local) + pinch.turn);
        t.x.set(local, t.x.at(local) + way.x);
        t.y.set(local, t.y.at(local) + way.y);
    });
}

void LayerDrag::endPinch() {
    if (layer() == nullptr || session_.project().isLocked(session_.selection())) return;
    session_.tweak("pinch", [](timeline::Clip& clip, Micros local) {
        timeline::Animated& rotation = clip.look.transform.rotation;
        const float now = rotation.at(local), quarter = std::round(now / 90) * 90;
        if (now != quarter && std::fabs(now - quarter) < kStickTurn) rotation.set(local, quarter);
    });
    session_.release();
}

void LayerDrag::drawGuides(Painter& p, const Rect& movie) const {
    if (upright_) {
        const float x = movie.center().x + *upright_ * movie.h;
        p.canvas.line({x, movie.y}, {x, movie.bottom()}, color::key, p.u(1));
    }
    if (level_) {
        const float y = movie.center().y + *level_ * movie.h;
        p.canvas.line({movie.x, y}, {movie.right(), y}, color::key, p.u(1));
    }
}

}  // namespace kortavo::ui
