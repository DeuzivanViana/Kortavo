#include "ui/scene_map.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "edit/together.h"
#include "ui/clip_name.h"

namespace kortavo::ui {
namespace {

using render::Vector;
using timeline::CameraContent;
using timeline::Clip;

constexpr float kReach = 26;                        // units around a handle that belong to it
constexpr float kStraight = 7;                      // units a finger may stray and still move along one direction
constexpr float kAhead = 1.5f;                      // canvas heights from the camera to where one takes its aim
constexpr float kFurthest = 10;                     // canvas heights, as in timeline/properties.cpp
constexpr float kLeast = 1.6f;                      // canvas heights that are always seen
constexpr float kSmallest = 6, kLargest = 1200;     // pixels for a canvas height
constexpr int kSteps = 24, kAllSteps = 360;         // of a way between two keyframes, and at most of all of it
constexpr float kShortest = 34;                     // units from a keyframe to its handles, which the camera would hide
constexpr Color kAcross = Color::fromHex(0xE5645C), kDown = Color::fromHex(0x7DBB62), kDeep = Color::fromHex(0x5E9BE8);

Vector sum(const Vector& a, const Vector& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vector aimOf(const render::View& view) { return sum(view.eye(), view.matrix.undone({0, 0, kAhead})); }

void drawDot(Painter& p, Point at, Color ink, float units) {
    const float side = p.u(units);
    p.canvas.fill({at.x - side / 2, at.y - side / 2, side, side}, ink, side / 2);
}

}  // namespace

void SceneMap::draw(Painter& p, Rect rect) {
    drawTabs(p, rect.cutTop(p.u(30)));
    rect.cutTop(p.u(6));
    map_ = rect;
    p.canvas.fill(rect, color::raised, p.u(radius::large));
    const Painter::Clipped clipped = p.clip(rect);

    const render::Scene scene = render::sceneAt(session_.project(), session_.playhead());
    std::vector<Vector> way, all{scene.view.eye(), aimOf(scene.view)};
    if (const Clip* camera = session_.project().clip(scene.camera)) way = wayOf(*camera);
    const Clip* selected = session_.selected();
    std::vector<Vector> layerWay;
    if (selected != nullptr && selected->id != scene.camera && selected->as<timeline::EffectContent>() == nullptr) layerWay = wayOf(*selected);
    std::vector<Handle> handles;
    for (const render::Stand& stand : scene.stands) {
        all.push_back(stand.body.place({}));
        handles.push_back({Part::Layer, stand.clip, stand.body.place({}), {}});
    }
    if (scene.camera != timeline::ClipId::None) {
        handles.push_back({Part::Aim, scene.camera, aimOf(scene.view), {}});
        handles.push_back({Part::Camera, scene.camera, scene.view.eye(), {}});
    }
    all.insert(all.end(), way.begin(), way.end());
    all.insert(all.end(), layerWay.begin(), layerWay.end());
    if (fits_) window_ = fitted(rect, all);
    for (Handle& handle : handles) handle.at = toScreen(handle.place);

    drawGrid(p);
    drawWay(p, layerWay);
    drawWay(p, way);
    for (const render::Stand& stand : scene.stands) drawStand(p, stand);
    drawCamera(p, scene);
    std::vector<Handle> bends;
    if (selected != nullptr && (selected->id == scene.camera || !layerWay.empty())) drawMoments(p, *selected, bends);
    handles.insert(handles.end(), bends.begin(), bends.end());
    noteTouches(p, std::move(handles));
}

void SceneMap::drawTabs(Painter& p, Rect rect) {
    static constexpr std::array<std::string_view, 3> kSides{"Above", "Side", "Front"};
    const float gap = p.u(6), width = (rect.w - 3 * gap) / 4;
    for (size_t i = 0; i < kSides.size(); i++) {
        p.chip(rect.cutLeft(width), kSides[i], static_cast<Side>(i) == side_, [this, i] {
            side_ = static_cast<Side>(i);
            fits_ = true;
        });
        rect.cutLeft(gap);
    }
    p.chip(rect, "See all", fits_, [this] { fits_ = true; });
}

// ---------------------------------------------------------------- from the scene to the map

Point SceneMap::flat(const Vector& place) const {
    switch (side_) {
        case Side::Above: return {place[0], -place[2]};
        case Side::Aside: return {place[2], place[1]};
        case Side::Front: break;
    }
    return {place[0], place[1]};
}

Vector SceneMap::deep(Point way) const {
    switch (side_) {
        case Side::Above: return {way.x, 0, -way.y};
        case Side::Aside: return {0, way.y, way.x};
        case Side::Front: break;
    }
    return {way.x, way.y, 0};
}

Point SceneMap::toScreen(const Vector& place) const {
    const Point at = flat(place), middle = map_.center();
    return {middle.x + (at.x - window_.middle.x) * window_.scale, middle.y + (at.y - window_.middle.y) * window_.scale};
}

SceneMap::Window SceneMap::fitted(const Rect& rect, const std::vector<Vector>& all) const {
    constexpr float kMost = std::numeric_limits<float>::max();
    Point least{kMost, kMost}, most{-kMost, -kMost};
    for (const Vector& place : all) {
        const Point at = flat(place);
        least = {std::min(least.x, at.x), std::min(least.y, at.y)};
        most = {std::max(most.x, at.x), std::max(most.y, at.y)};
    }
    const float scale = std::min(rect.w / std::max(most.x - least.x, kLeast), rect.h / std::max(most.y - least.y, kLeast)) * 0.78f;
    return {{(least.x + most.x) / 2, (least.y + most.y) / 2}, std::clamp(scale, kSmallest, kLargest)};
}

std::vector<Vector> SceneMap::wayOf(const Clip& clip) const {
    Clip copy = clip;
    const edit::Numbers pose = edit::poseOf(copy), place = edit::placeOf(copy);
    const std::vector<Micros> times = edit::keyTimes(pose);
    if (times.size() < 2) return {};
    const auto* camera = clip.as<CameraContent>();
    std::vector<Vector> way;
    // Every keyframe is one of the places, or its corner would be cut off.
    const int steps = std::clamp(kAllSteps / static_cast<int>(times.size() - 1), 1, kSteps);
    const auto add = [&](Micros at) { way.push_back(camera != nullptr ? render::viewAt(*camera, at).eye() : Vector{place[0]->at(at), place[1]->at(at), place[2]->at(at)}); };
    for (size_t k = 0; k + 1 < times.size(); k++) {
        for (int i = 0; i < steps; i++) add(times[k] + (times[k + 1] - times[k]) * i / steps);
    }
    add(times.back());
    return way;
}

// ---------------------------------------------------------------- what is there

void SceneMap::drawGrid(Painter& p) const {
    // Lines at whole canvas heights, or further apart when they would be too many.
    float step = 0.5f;
    while (step * window_.scale < p.u(18)) step *= 2;
    const Point middle = map_.center();
    const auto lines = [&](float from, float length, float center, float offset, bool across) {
        const float first = std::ceil((center - length / 2 / window_.scale) / step) * step;
        for (float at = first; at < center + length / 2 / window_.scale; at += step) {
            const float place = offset + (at - center) * window_.scale;
            const Color ink = std::fabs(at) < step / 2 ? color::faint : color::line.withAlpha(0.45f);
            if (across) p.canvas.line({place, from}, {place, from + map_.h}, ink, p.u(0.8f));
            else p.canvas.line({from, place}, {from + map_.w, place}, ink, p.u(0.8f));
        }
    };
    lines(map_.y, map_.w, window_.middle.x, middle.x, true);
    lines(map_.x, map_.h, window_.middle.y, middle.y, false);
    // Which direction is which, in the colors all programs for 3D have.
    constexpr std::array<std::string_view, 3> kNames{"X", "Y", "Z"};
    constexpr std::array<Color, 3> kInks{kAcross, kDown, kDeep};
    const Point corner{map_.x + p.u(side_ == Side::Above ? 16 : 18), side_ == Side::Above ? map_.bottom() - p.u(16) : map_.y + p.u(16)};
    for (size_t i = 0; i < 3; i++) {
        Vector axis{};
        axis[i] = 1;
        const Point way = flat(axis);
        if (way.x == 0 && way.y == 0) continue;
        p.canvas.line(corner, {corner.x + way.x * p.u(22), corner.y + way.y * p.u(22)}, kInks[i], p.u(2));
        const Point end{corner.x + way.x * p.u(31), corner.y + way.y * p.u(31)};
        p.label(Rect{end.x, end.y, 0, 0}.inset(-p.u(8), -p.u(8)), kNames[i], Font::Small, kInks[i], ui::Side::Center);
    }
}

void SceneMap::drawWay(Painter& p, const std::vector<Vector>& way) const {
    for (size_t i = 1; i < way.size(); i++) p.canvas.line(toScreen(way[i - 1]), toScreen(way[i]), color::key.withAlpha(0.8f), p.u(1.6f));
}

void SceneMap::drawMoments(Painter& p, const Clip& clip, std::vector<Handle>& handles) {
    Clip copy = clip;
    const edit::Numbers pose = edit::poseOf(copy), place = edit::placeOf(copy);
    const std::vector<Micros> times = edit::keyTimes(pose);
    if (times.size() < 2) return;
    const auto* camera = clip.as<CameraContent>();
    const Micros local = session_.localTime(clip);
    for (size_t i = 0; i < times.size(); i++) {
        const Micros at = times[i];
        const Point here = toScreen(camera != nullptr ? render::viewAt(*camera, at).eye() : Vector{place[0]->at(at), place[1]->at(at), place[2]->at(at)});
        if (std::llabs(at - local) > timeline::kKeyframeReach) {
            drawDot(p, here, color::key, 8);
            p.onTap(Rect{here.x, here.y, 0, 0}.inset(-p.u(14), -p.u(14)), [this, to = clip.start + std::min(at, clip.duration - 1)] {
                session_.pause();
                session_.seek(to);
            });
            continue;
        }
        const std::array bends{place[0]->bendAt(local), place[1]->bendAt(local), place[2]->bendAt(local)};
        for (const bool out : {false, true}) {
            if (out ? i + 1 == times.size() : i == 0) continue;
            Vector way{};
            for (size_t axis = 0; axis < 3; axis++) way[axis] = out ? bends[axis].out : bends[axis].in;
            const Point end = toScreen(way), origin = toScreen({});
            Point aside{end.x - origin.x, end.y - origin.y};
            // One that is short or comes towards the eye is still there to be taken.
            const float length = std::hypot(aside.x, aside.y), least = p.u(kShortest);
            if (length < 1) aside = {out ? least : -least, 0};
            else if (length < least) aside = {aside.x / length * least, aside.y / length * least};
            const Point knob{here.x + aside.x, here.y + aside.y};
            p.canvas.line(here, knob, color::key, p.u(1.4f));
            drawDot(p, knob, color::key, 12);
            handles.push_back({out ? Part::Out : Part::In, clip.id, way, knob});
        }
    }
}

void SceneMap::drawStand(Painter& p, const render::Stand& stand) const {
    const Clip* clip = session_.project().clip(stand.clip);
    if (clip == nullptr) return;
    const bool isSelected = stand.clip == session_.selection();
    const Color ink = isSelected ? color::accent : color::muted;
    const float w = stand.width / 2, h = stand.height / 2, d = stand.thickness / 2;
    constexpr std::array<Point, 4> kCorners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    std::array<Point, 4> near, far;
    for (size_t i = 0; i < 4; i++) {
        near[i] = toScreen(stand.body.place({kCorners[i].x * w, kCorners[i].y * h, -d}));
        far[i] = toScreen(stand.body.place({kCorners[i].x * w, kCorners[i].y * h, d}));
    }
    for (size_t i = 0; i < 4; i++) {
        p.canvas.line(near[i], near[(i + 1) % 4], ink, p.u(1.6f));
        if (d == 0) continue;
        p.canvas.line(far[i], far[(i + 1) % 4], ink, p.u(1.6f));
        p.canvas.line(near[i], far[i], ink, p.u(1.6f));
    }
    const Point middle = toScreen(stand.body.place({}));
    drawDot(p, middle, ink, isSelected ? 12 : 9);
    p.label({middle.x + p.u(9), middle.y - p.u(17), p.u(84), p.u(15)}, nameOf(session_.project(), *clip), Font::Small, ink);
}

// The camera, and the edges of what it sees.
void SceneMap::drawCamera(Painter& p, const render::Scene& scene) const {
    const bool isThere = scene.camera != timeline::ClipId::None;
    const Color ink = !isThere ? color::faint : scene.camera == session_.selection() ? color::accent : color::text;
    const Point eye = toScreen(scene.view.eye());
    const float h = kAhead / (2 * render::kEye * scene.view.lens), w = h * session_.project().canvas.aspect();
    constexpr std::array<Point, 4> kCorners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    std::array<Point, 4> ends;
    for (size_t i = 0; i < 4; i++) ends[i] = toScreen(sum(scene.view.eye(), scene.view.matrix.undone({kCorners[i].x * w, kCorners[i].y * h, kAhead})));
    for (size_t i = 0; i < 4; i++) {
        p.canvas.line(eye, ends[i], ink.withAlpha(0.5f), p.u(1.2f));
        p.canvas.line(ends[i], ends[(i + 1) % 4], ink.withAlpha(0.5f), p.u(1.2f));
    }
    if (isThere) {
        const Point aim = toScreen(aimOf(scene.view));
        const float side = p.u(12);
        p.canvas.outline({aim.x - side / 2, aim.y - side / 2, side, side}, ink, side / 2, p.u(2));
    }
    drawDot(p, eye, ink, 24);
    p.icon(Rect{eye.x, eye.y, 0, 0}.inset(-p.u(12), -p.u(12)), Icon::Camera, color::background, 15);
}

// ---------------------------------------------------------------- fingers

void SceneMap::noteTouches(Painter& p, std::vector<Handle> handles) {
    p.onDrag(map_, {.begin = [this, handles = std::move(handles), reach = kReach * p.view.unit](Point at) {
                        session_.pause();
                        held_.reset();
                        start_ = window_.middle;
                        fits_ = false;  // or it would move under the finger
                        float nearest = reach;
                        for (const Handle& handle : handles) {
                            const Point place = handle.at;
                            // Of several at one place, the one being worked on goes first.
                            const float distance = std::hypot(place.x - at.x, place.y - at.y) - (handle.clip == session_.selection() ? reach / 4 : 0);
                            if (distance >= nearest) continue;
                            nearest = distance;
                            held_ = handle;
                        }
                        refused_ = held_ && !session_.mayMove(held_->clip);
                    },
                    .move = [this, straight = p.u(kStraight)](Point, Point delta) {
                        if (refused_) return;
                        if (!held_) {
                            window_.middle = {start_.x - delta.x / window_.scale, start_.y - delta.y / window_.scale};
                            return;
                        }
                        if (std::fabs(delta.x) < straight) delta.x = 0;
                        if (std::fabs(delta.y) < straight) delta.y = 0;
                        move(*held_, deep({delta.x / window_.scale, delta.y / window_.scale}));
                    },
                    .end = [this](Point) { session_.release(); }});
    p.touch.onPinch(map_, {.move = [this](const Pinch& pinch) {
                               fits_ = false;
                               window_.scale = std::clamp(window_.scale * pinch.scale, kSmallest, kLargest);
                               window_.middle.x -= (pinch.to.x - pinch.from.x) / window_.scale;
                               window_.middle.y -= (pinch.to.y - pinch.from.y) / window_.scale;
                           },
                           .end = {}});
}

// Every time from where it was when the finger came down.
void SceneMap::move(const Handle& handle, const Vector& way) const {
    session_.drag([&](timeline::Project& project) {
        Clip* clip = project.clip(handle.clip);
        if (clip == nullptr) return Status::success();
        const Micros local = session_.localTime(*clip);
        const edit::Numbers pose = edit::poseOf(*clip), place = edit::placeOf(*clip);
        if (handle.part == Part::Aim) {
            CameraContent& camera = *clip->as<CameraContent>();
            const render::Aim aim = render::aimAt(camera, local, sum(handle.place, way));
            edit::setTogether(pose, edit::Numbers{&camera.lookX, &camera.lookY}, std::array{std::clamp(aim.up, -89.0f, 89.0f), aim.aside}, local);
            return Status::success();
        }
        if (handle.part == Part::In || handle.part == Part::Out) {
            const Vector to = sum(handle.place, way);
            edit::bendThrough(pose, place, local, handle.part == Part::Out, to);
            return Status::success();
        }
        std::array<float, 3> to{};
        for (size_t i = 0; i < 3; i++) to[i] = std::clamp(place[i]->at(local) + way[i], -kFurthest, kFurthest);
        edit::setTogether(pose, place, to, local);
        return Status::success();
    });
}

}  // namespace kortavo::ui
