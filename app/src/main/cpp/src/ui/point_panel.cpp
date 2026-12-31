#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

#include "edit/point_snapping.h"
#include "edit/points.h"
#include "render/shape_source.h"
#include "studio/outlining.h"
#include "ui/magnifier.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using edit::Handle;
using edit::NodePlace;
using timeline::Clip;
using timeline::Contour;
using timeline::Node;
using timeline::Path;
using timeline::ShapeContent;

constexpr float kReach = 24;       // of a finger, in units
constexpr float kOnTheWay = 16;    // so near to the outline, a new point lies on it
constexpr float kFine = 0.3f;      // how much slower than the finger the pad moves a point
constexpr float kSticks = 7, kSticksFine = 3;  // how far a line pulls, in units: under the finger, and from the pad
// How far a finger may slip before a point goes with it, in units: less for a point that is chosen already.
constexpr float kSlips = 22, kSlipsChosen = 12;
constexpr Color kShade{0, 0, 0, 150}, kUnderLine{40, 40, 40, 255};  // behind points and lines, which may lie on any picture
constexpr float kRoomy = 15;       // with less room for each point, those of the other contours are drawn small

float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

// From places of a path to the screen: turned, scaled and mirrored as what it belongs to is.
struct View {
    Point middle;
    float acrossX = 1, acrossY = 0, downX = 0, downY = 1;  // where one canvas height to the right and down leads
    Point half{0.5f, 0.5f};                                 // half the size of what the places are measured by

    Point heights(Point p) const { return {middle.x + p.x * acrossX + p.y * downX, middle.y + p.x * acrossY + p.y * downY}; }
    Point place(float x, float y) const { return heights({x * half.x, y * half.y}); }
    // A way on the screen as one of the path.
    Point inverse(Point way) const {
        const float d = acrossX * downY - downX * acrossY;
        // Before it was on the picture, or when it is flat, there is no way back.
        if (std::fabs(d) < 1e-9f || half.x <= 0 || half.y <= 0) return {};
        return {(way.x * downY - way.y * downX) / d / half.x, (way.y * acrossX - way.x * acrossY) / d / half.y};
    }
    View magnified(float times, Point from, Point to) const {
        View view = *this;
        view.middle = {to.x + (middle.x - from.x) * times, to.y + (middle.y - from.y) * times};
        for (float* way : {&view.acrossX, &view.acrossY, &view.downX, &view.downY}) *way *= times;
        return view;
    }
};

// ---------------------------------------------------------------- whose points they are

// How a way within a layer is seen on the movie, before the place of the layer.
Point wayOn(const render::Layer& layer, const Rect& movie, float x, float y) {
    const float angle = layer.rotation * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle);
    const auto [across, down] = layer.slant.place(x, y);
    return {(c * across - s * down) * movie.h, (s * across + c * down) * movie.h};
}
Point middleOf(const render::Layer& layer, const Rect& movie) { return {movie.center().x + layer.x * movie.h, movie.center().y + layer.y * movie.h}; }

// What a clip has a path for. Another one is another entry.
struct Formed {
    Path* (*path)(Clip& clip);  // null: the clip has none now
    Point (*half)(const Clip& clip, Micros local, const View& seen);
    View (*view)(const Clip& clip, Micros local, const render::Layer& layer, const Rect& movie);
    bool opens;  // whether a contour may end where it did not begin
};

constexpr Formed kShape{
    [](Clip& clip) {
        auto* shape = clip.as<ShapeContent>();
        return shape != nullptr && shape->outline == "path" ? &shape->path : nullptr;
    },
    [](const Clip& clip, Micros local, const View&) {
        const auto& shape = *clip.as<ShapeContent>();
        return Point{std::max(shape.width.at(local), 0.002f) / 2, std::max(shape.height.at(local), 0.002f) / 2};
    },
    [](const Clip& clip, Micros local, const render::Layer& layer, const Rect& movie) {
        const Point across = wayOn(layer, movie, (layer.flipX ? -layer.scale : layer.scale) * layer.stretchX, 0), down = wayOn(layer, movie, 0, (layer.flipY ? -layer.scale : layer.scale) * layer.stretchY);
        return View{middleOf(layer, movie), across.x, across.y, down.x, down.y, kShape.half(clip, local, {})};
    },
    true,
};

// The mask lies on the picture as it is seen: mirroring the picture does not mirror it, and stretching only makes it larger.
constexpr Formed kMask{
    [](Clip& clip) { return clip.look.mask.shape == timeline::MaskShape::Free ? &clip.look.mask.path : nullptr; },
    [](const Clip&, Micros, const View& seen) { return seen.half; },
    [](const Clip&, Micros, const render::Layer& layer, const Rect& movie) {
        const timeline::Mask& mask = layer.mask;
        const float halfWidth = layer.width * layer.scale * layer.stretchX / 2, halfHeight = layer.height * layer.scale * layer.stretchY / 2;
        const float angle = mask.rotation * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle), half = std::max(mask.size * halfHeight, 0.001f);
        const Point middle = middleOf(layer, movie), aside = wayOn(layer, movie, mask.x * halfWidth, mask.y * halfHeight), across = wayOn(layer, movie, c, s), down = wayOn(layer, movie, -s, c);
        return View{{middle.x + aside.x, middle.y + aside.y}, across.x, across.y, down.x, down.y, {half, half}};
    },
    false,
};

// The points of a path, on the preview: to choose, move, add and take away; with a pad for small steps and a magnifier.
class PointPanel final : public ClipPanel {
public:
    PointPanel(Desk& desk, const Formed& formed) : ClipPanel(desk), formed_(formed) {
        session().pause();
        if (edit::exists(path(), {0, 0})) chosen_ = {{0, 0}};
    }

    std::string_view title() const override { return contours_ ? "Contours" : adds_ ? "Tap where a new point goes" : "Edit points"; }
    float height() const override { return 366; }
    bool stillFits() const override { return ClipPanel::stillFits() && formed_.path(const_cast<Clip&>(clip())) != nullptr; }

    bool looksClosely() const override { return true; }

    bool onKey(Key key) override {
        if (key == Key::Back && (contours_ || adds_)) {
            contours_ = adds_ = false;
            return true;
        }
        if ((key == Key::Delete || key == Key::Backspace) && !chosen_.empty()) {
            remove();
            return true;
        }
        return false;
    }

    void draw(Painter& p, Rect rect) override {
        forget();
        drawTools(p, rect.cutTop(p.u(40)));
        rect.cutTop(p.u(4));
        if (contours_) return drawContours(p, rect);
        drawWalk(p, rect.cutTop(p.u(34)));
        rect.cutTop(p.u(4));
        drawEasings(p, rect);
        if (!chosen_.empty()) drawRound(p, rect.cutBottom(p.u(Column::kRow)));
        rect.cutBottom(p.u(4));
        if (preferences().get().pointLens) {
            drawLens(p, rect.cutLeft(std::min(rect.h, rect.w * 0.45f)));
            rect.cutLeft(p.u(8));
        }
        drawPad(p, rect);
    }

    void drawOver(Painter& p, const Rect& movie) override {
        forget();
        if (!look(p, movie)) return;
        drawGuides(p, view_);
        drawPath(p, view_, false);
        p.onTouch(movie, [this](Point at) { tap(at); });
        p.onDrag(movie, {.begin = [this](Point at) { take(at); }, .move = [this](Point at, Point delta) { drag(at, delta); }, .end = [this](Point) { letGo(); }});
        if (box_) {
            const Rect box = *box_;
            p.canvas.fill(box, color::accent.withAlpha(0.18f), 0);
            p.canvas.outline(box, color::accent, 0, p.u(1));
        }
    }

private:
    storage::PreferencesFile& preferences() const { return session().tools().preferences; }
    const Path& path() const { return *formed_.path(const_cast<Clip&>(clip())); }
    const Node& nodeAt(NodePlace place) const { return path()[place.contour].nodes[place.node]; }
    timeline::Point half() const {
        const Point size = formed_.half(clip(), local(), view_);
        return {size.x, size.y};
    }
    std::vector<NodePlace> chosen() const { return {chosen_.begin(), chosen_.end()}; }

    void change(const std::string& what, const std::function<void(Path&, Micros)>& change) const {
        session().tweak(what, [&](Clip& c, Micros at) { change(*formed_.path(c), at); });
    }
    void changeOnce(const std::function<void(Path&, Micros)>& change) const {
        this->change("points", change);
        session().release();
    }

    // Points that undo has taken away.
    void forget() {
        std::erase_if(chosen_, [this](NodePlace place) { return !edit::exists(path(), place); });
        if (contour_ >= path().size()) contour_ = 0;
    }

    void choose(NodePlace place) {
        chosen_ = {place};
        contour_ = place.contour;
    }

    // ---------------------------------------------------------------- the tools

    void drawTools(Painter& p, Rect bar) {
        const float width = bar.w / 8;
        const bool any = !chosen_.empty();
        const auto tool = [&](Icon icon, bool enabled, Painter::Action action, bool on = false, Color ink = color::text) {
            const Rect place = bar.cutLeft(width);
            if (on) p.canvas.fill(place.centered(p.u(34)), color::raised, p.u(radius::medium));
            p.iconButton(place, icon, std::move(action), on ? color::accent : ink, enabled);
        };
        const bool smooth = any && std::all_of(chosen_.begin(), chosen_.end(), [this](NodePlace place) { return nodeAt(place).smooth; });
        tool(Icon::Contour, true, [this] { contours_ = !contours_; }, contours_);
        tool(Icon::Add, true, [this] {
            adds_ = !adds_;
            contours_ = false;
        }, adds_);
        tool(Icon::Delete, any, [this] { remove(); }, false, any ? color::danger : color::faint);
        tool(smooth ? Icon::Corner : Icon::Smooth, any, [this, smooth] { changeOnce([&](Path& path, Micros) { edit::setSmooth(path, chosen(), !smooth, half()); }); });
        tool(Icon::Select, true, [this] { chooseContour(); });
        tool(Icon::Previous, true, [this] { goToKey(-1); });
        const bool isKey = edit::hasKey(path(), local());
        tool(isKey ? Icon::KeyframeOn : Icon::Keyframe, true, [this, isKey] { changeOnce([isKey](Path& path, Micros at) { edit::setKey(path, at, !isKey); }); }, false,
             edit::isMoving(path()) ? color::key : color::text);
        tool(Icon::Next, true, [this] { goToKey(1); });
    }

    // From point to point without touching the picture, and how the finger moves them.
    void drawWalk(Painter& p, Rect bar) {
        const size_t count = path()[contour_].nodes.size();
        const std::string where = chosen_.size() == 1 ? std::to_string(chosen_.begin()->node + 1) + " of " + std::to_string(count) : std::to_string(chosen_.empty() ? count : chosen_.size()) + (chosen_.empty() ? " points" : " chosen");
        Rect walk = bar.cutLeft(p.u(168));
        p.canvas.fill(walk, color::raised, p.u(radius::medium));
        p.iconButton(walk.cutLeft(p.u(44)), Icon::Back, [this] { step(-1); });
        p.iconButton(walk.cutRight(p.u(44)), Icon::Forward, [this] { step(1); });
        p.label(walk, where, Font::Body, color::text, Side::Center);
        const auto option = [&](Icon icon, bool storage::Preferences::*member, std::string_view on, std::string_view off) {
            const bool now = preferences().get().*member;
            const Rect place = bar.cutRight(p.u(44));
            if (now) p.canvas.fill(place.centered(p.u(34)), color::raised, p.u(radius::medium));
            p.iconButton(place, icon, [this, member, says = std::string(now ? off : on)] {
                preferences().change([member](storage::Preferences& to) { to.*member = !(to.*member); });
                session().say(says);
            }, now ? color::accent : color::muted);
        };
        option(Icon::Search, &storage::Preferences::pointLens, "The magnifier is shown", "The magnifier is hidden");
        option(Icon::Magnet, &storage::Preferences::pointSnapping, "Points stick to the grid, the middle and each other", "Points move freely");
        option(preferences().get().pointLock ? Icon::Lock : Icon::Unlock, &storage::Preferences::pointLock, "Locked: a touch on the picture only chooses, the pad moves", "Points can be dragged on the picture");
    }

    void remove() {
        changeOnce([this](Path& path, Micros) {
            Path left = path;
            edit::removeNodes(left, chosen());
            if (!left.empty()) path = std::move(left);
        });
        chosen_.clear();
    }

    // All points of the contour, or everything when they are chosen already.
    void chooseContour() {
        const auto add = [this](size_t contour) {
            for (size_t i = 0; i < path()[contour].nodes.size(); i++) chosen_.insert({contour, i});
        };
        const size_t before = chosen_.size();
        chosen_.clear();
        add(contour_);
        if (chosen_.size() != before) return;
        for (size_t i = 0; i < path().size(); i++) add(i);
        if (chosen_.size() == before) chosen_.clear();
    }

    void step(int by) {
        const size_t count = path()[contour_].nodes.size();
        const size_t now = chosen_.empty() ? 0 : chosen_.begin()->node;
        choose({contour_, (now + count + static_cast<size_t>(by + static_cast<int>(count))) % count});
    }

    void goToKey(int direction) const {
        const std::vector<Micros> times = edit::keyTimes(path());
        std::optional<Micros> to;
        for (const Micros time : times) {
            if (direction < 0 && time < local() - timeline::kKeyframeReach) to = time;
            if (direction > 0 && time > local() + timeline::kKeyframeReach && !to) to = time;
        }
        if (to) session().seek(clip().start + std::min(*to, clip().duration - 1));
        else if (times.empty()) session().say("Tap the diamond, go to another moment and move points: the form changes from one to the other");
    }

    // How the form changes from one keyframe to the next, while the playhead is between two.
    void drawEasings(Painter& p, Rect& rect) {
        const timeline::Keyframe* key = path().empty() ? nullptr : path().front().nodes.front().x.segmentAt(local());
        if (key == nullptr) return;
        std::vector<std::string_view> names;
        int current = -1;
        for (const timeline::EasingEntry& entry : timeline::easings()) {
            if (entry.easing == key->easing) current = static_cast<int>(names.size());
            names.push_back(entry.label);
        }
        p.chips(rect.cutTop(p.u(32)), names, current, easings_, [this](int i) {
            changeOnce([i](Path& path, Micros at) { edit::setEasing(path, at, timeline::easings()[static_cast<size_t>(i)].easing); });
        });
        rect.cutTop(p.u(4));
    }

    void drawRound(Painter& p, const Rect& rect) {
        const Node& node = nodeAt(*chosen_.begin());
        const float value = node.round.at(local());
        if (node.smooth) p.label(rect, "A curved point. Move its two handles on the picture", Font::Small, color::muted);
        else tune(p, rect, "Round", value, {0, 0.5f, 0}, partOf(value, 0.5f), [this](Clip& c, Micros at, float to) { edit::setRound(*formed_.path(c), chosen(), at, to); });
    }

    // ---------------------------------------------------------------- the contours

    void drawContours(Painter& p, Rect rect) {
        p.button(rect.cutBottom(p.u(40)).inset(0, p.u(2)), "Add contour", [this] {
            std::optional<size_t> added;
            changeOnce([&](Path& path, Micros) { added = edit::addContour(path, half()); });
            if (added) takeContour(*added);
        }, ButtonStyle::Accent, Icon::Add);
        Column rows(p, rect, list_, listLength_);
        for (size_t i = 0; i < path().size(); i++) {
            const Contour& contour = path()[i];
            Rect row = rows.row(42).inset(0, p.u(2));
            if (!p.visible(row)) continue;
            p.canvas.fill(row, color::raised, p.u(radius::medium));
            if (i == contour_) p.canvas.outline(row, color::accent, p.u(radius::medium), p.u(1.5f));
            p.onTap(row, [this, i] { takeContour(i); });
            row.cutLeft(p.u(12));
            const auto button = [&](Icon icon, Painter::Action action, Color ink = color::text) { p.iconButton(row.cutRight(p.u(38)), icon, std::move(action), ink); };
            button(Icon::Delete, [this, i] {
                if (path().size() == 1) return session().say("A form needs one contour");
                changeOnce([i](Path& path, Micros) { edit::removeContour(path, i); });
                chosen_.clear();
            }, color::danger);
            button(Icon::Duplicate, [this, i] {
                std::optional<size_t> copy;
                changeOnce([&](Path& path, Micros) { copy = edit::duplicateContour(path, i); });
                if (copy) takeContour(*copy);
            });
            if (formed_.opens) button(contour.closed ? Icon::Link : Icon::Unlink, [this, i] { changeOnce([i](Path& path, Micros) { path[i].closed = !path[i].closed; }); });
            p.label(row, "Contour " + std::to_string(i + 1) + "  ·  " + std::to_string(contour.nodes.size()) + " points" + (contour.closed ? "" : ", open"));
        }
    }

    void takeContour(size_t contour) {
        chosen_.clear();
        contour_ = contour;
        for (size_t i = 0; i < path()[contour].nodes.size(); i++) chosen_.insert({contour, i});
    }

    // ---------------------------------------------------------------- pad and magnifier

    // Moves all chosen points so that `anchor` gets to `wanted`, or to what it sticks to near there.
    void moveTo(NodePlace anchor, timeline::Point wanted, float reach) {
        guides_ = {};
        if (preferences().get().pointSnapping) {
            // On the screen always as far, but never past the next line of the grid.
            const float within = std::min(reach * unit_ / std::max(std::hypot(view_.acrossX, view_.acrossY), 1.0f), edit::kPointGrid / 2);
            guides_ = edit::snapPoint(edit::restingPoints(path(), chosen(), local()), wanted, half(), within);
            wanted = guides_.place;
        }
        change("move points", [&](Path& path, Micros at) {
            const Node& node = path[anchor.contour].nodes[anchor.node];
            edit::moveNodes(path, chosen(), at, {wanted.x - node.x.at(at), wanted.y - node.y.at(at)});
        });
    }

    void drawGuides(Painter& p, const View& view) const {
        constexpr float kFar = 2;  // canvas heights: over the whole picture
        const auto draw = [&](Point from, Point to) { p.canvas.line(view.heights(from), view.heights(to), color::accent, p.u(1)); };
        if (guides_.guideAcross) draw({*guides_.guideAcross * view.half.x, -kFar}, {*guides_.guideAcross * view.half.x, kFar});
        if (guides_.guideDown) draw({-kFar, *guides_.guideDown * view.half.y}, {kFar, *guides_.guideDown * view.half.y});
    }

    // The lines points stick to, as far as the magnifier sees.
    void drawGrid(Painter& p, const View& view, const Rect& window) const {
        const float d = view.acrossX * view.downY - view.downX * view.acrossY;
        if (std::fabs(d) < 1e-6f) return;
        const float reach = std::hypot(window.w, window.h) / 2 / std::sqrt(std::fabs(d));
        const Point way{window.center().x - view.middle.x, window.center().y - view.middle.y};
        const Point middle{(way.x * view.downY - way.y * view.downX) / d, (way.y * view.acrossX - way.x * view.acrossY) / d};
        const int lines = std::min(static_cast<int>(reach / edit::kPointGrid) + 1, 24);
        const auto nearest = [](float at) { return std::round(at / edit::kPointGrid) * edit::kPointGrid; };
        for (int i = -lines; i <= lines; i++) {
            const float x = nearest(middle.x) + static_cast<float>(i) * edit::kPointGrid, y = nearest(middle.y) + static_cast<float>(i) * edit::kPointGrid;
            p.canvas.line(view.heights({x, middle.y - reach}), view.heights({x, middle.y + reach}), color::onPicture.withAlpha(0.16f), p.u(0.8f));
            p.canvas.line(view.heights({middle.x - reach, y}), view.heights({middle.x + reach, y}), color::onPicture.withAlpha(0.16f), p.u(0.8f));
        }
    }

    void drawPad(Painter& p, const Rect& rect) {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        const std::string_view hint = chosen_.empty() ? "Tap a point on the picture, or draw a box around some" : chosen_.size() == 1 ? "Swipe here to move the point in small steps" : "Swipe here to move the points in small steps";
        p.paragraph(rect.inset(p.u(14), p.u(14)), hint, Font::Small, color::muted);
        p.onDrag(rect, {.begin = [this](Point) {
                            if (!chosen_.empty()) start_ = placeOf(*chosen_.begin());
                        },
                        .move = [this](Point, Point delta) {
                            if (chosen_.empty()) return;
                            const Point way = view_.inverse({delta.x * kFine, delta.y * kFine});
                            moveTo(*chosen_.begin(), {start_.x + way.x, start_.y + way.y}, kSticksFine);
                        },
                        .end = [this](Point) {
                            guides_ = {};
                            session().release();
                        }});
    }

    void drawLens(Painter& p, const Rect& rect) {
        const Point from = focus();
        drawMagnifier(p, rect, session().stage().texture(), movie_, from, [&] {
            const View near = view_.magnified(kMagnified, from, rect.center());
            if (preferences().get().pointSnapping) drawGrid(p, near, rect);
            drawGuides(p, near);
            drawPath(p, near, true, rect);
        });
    }

    // What the magnifier looks at.
    Point focus() const {
        if (held_ && heldHandle_) return handlePlace(view_, *held_, *heldHandle_);
        if (held_) return nodePlace(view_, *held_);
        return chosen_.empty() ? view_.middle : nodePlace(view_, *chosen_.begin());
    }

    // ---------------------------------------------------------------- on the preview

    // Notes where the shape is now. False when it is not on the picture.
    bool look(Painter& p, const Rect& movie) {
        movie_ = movie;
        unit_ = p.u(1);
        const render::FramePlan plan = render::planFrame(session().project(), session().shownTime());
        for (const render::Step& step : plan.steps) {
            const auto* drawn = std::get_if<render::DrawLayer>(&step);
            if (drawn == nullptr || drawn->layer.clip != clip().id) continue;
            view_ = formed_.view(clip(), local(), drawn->layer, movie);
            return true;
        }
        return false;
    }

    timeline::Point placeOf(NodePlace place) const { return {nodeAt(place).x.at(local()), nodeAt(place).y.at(local())}; }
    Point nodePlace(const View& view, NodePlace place) const { return view.place(nodeAt(place).x.at(local()), nodeAt(place).y.at(local())); }
    Point handlePlace(const View& view, NodePlace place, Handle handle) const {
        const Node& node = nodeAt(place);
        const bool isOut = handle == Handle::Out;
        return view.place(node.x.at(local()) + (isOut ? node.outX : node.inX).at(local()), node.y.at(local()) + (isOut ? node.outY : node.inY).at(local()));
    }
    bool hasHandle(NodePlace place, Handle handle) const {
        const Point at = handlePlace(view_, place, handle);
        return distance(at, nodePlace(view_, place)) > 0.5f;
    }

    void drawPath(Painter& p, const View& view, bool isLens, std::optional<Rect> window = std::nullopt) const {
        const auto seen = [&](Point a, Point b) {
            return !window || (std::max(a.x, b.x) >= window->x && std::min(a.x, b.x) <= window->right() && std::max(a.y, b.y) >= window->y && std::min(a.y, b.y) <= window->bottom());
        };
        const auto drawLines = [&](float thickness, const std::function<Color(size_t contour)>& ink) {
            for (size_t c = 0; c < path().size(); c++) {
                const render::Way way = render::wayOf(path()[c], local(), half().x * 2, half().y * 2);
                for (size_t i = 1; i < way.points.size(); i++) {
                    const Point a = view.heights({way.points[i - 1].x, way.points[i - 1].y}), b = view.heights({way.points[i].x, way.points[i].y});
                    if (seen(a, b)) p.canvas.line(a, b, ink(c), p.u(thickness));
                }
            }
        };
        drawLines(3, [](size_t) { return kUnderLine; });
        drawLines(1.4f, [this](size_t contour) { return contour == contour_ ? color::accent : color::onPicture; });
        const bool many = !isLens && tight();
        for (size_t c = 0; c < path().size(); c++) {
            const Contour& contour = path()[c];
            for (size_t i = 0; i < contour.nodes.size(); i++) {
                const NodePlace place{c, i};
                const Point at = nodePlace(view, place);
                if (!seen(at, at)) continue;
                const bool on = chosen_.contains(place);
                if (on && chosen_.size() <= 2) {
                    for (const Handle handle : {Handle::In, Handle::Out}) {
                        if (!hasHandle(place, handle)) continue;
                        const Point end = handlePlace(view, place, handle);
                        p.canvas.line(at, end, color::key, p.u(1.2f));
                        p.canvas.fill({end.x - p.u(4), end.y - p.u(4), p.u(8), p.u(8)}, color::key, p.u(4));
                    }
                }
                const float side = p.u(on ? 10 : many && c != contour_ ? 2.5f : 6.5f);
                const Rect mark{at.x - side / 2, at.y - side / 2, side, side};
                const float edge = p.u(many ? 0.8f : 1.2f);
                p.canvas.fill(mark.inset(-edge, -edge), kShade, contour.nodes[i].smooth ? side / 2 + edge : p.u(2.5f));
                p.canvas.fill(mark, on ? color::accent : color::onPicture, contour.nodes[i].smooth ? side / 2 : p.u(1.5f));
            }
        }
    }

    // Whether the points lie so close on the preview that they would cover the form.
    bool tight() const {
        float length = 0;
        for (const Contour& contour : path()) {
            const render::Way way = render::wayOf(contour, local(), half().x * 2, half().y * 2);
            for (size_t i = 1; i < way.points.size(); i++) length += distance(view_.heights({way.points[i - 1].x, way.points[i - 1].y}), view_.heights({way.points[i].x, way.points[i].y}));
        }
        return length < kRoomy * unit_ * static_cast<float>(edit::nodeCount(path()));
    }

    std::optional<NodePlace> nearestNode(Point at) const {
        std::optional<NodePlace> best;
        float nearest = kReach * unit_;
        for (size_t c = 0; c < path().size(); c++) {
            for (size_t i = 0; i < path()[c].nodes.size(); i++) {
                const NodePlace place{c, i};
                // One that is chosen already is meant rather than its neighbour.
                const float d = distance(at, nodePlace(view_, place)) * (chosen_.contains(place) ? 0.6f : 1);
                if (d < nearest) {
                    nearest = d;
                    best = place;
                }
            }
        }
        return best;
    }

    void tap(Point at) {
        if (adds_) return add(at);
        if (const auto place = nearestNode(at)) choose(*place);
        else chosen_.clear();
    }

    // On the outline when the finger is near it; or a new end of the way.
    void add(Point at) {
        struct Found {
            NodePlace after;
            float part, distance;
        };
        std::optional<Found> found;
        for (size_t c = 0; c < path().size(); c++) {
            const render::Way way = render::wayOf(path()[c], local(), half().x * 2, half().y * 2);
            for (size_t i = 1; i < way.points.size(); i++) {
                if (way.from[i] != way.from[i - 1]) continue;
                const Point a = view_.heights({way.points[i - 1].x, way.points[i - 1].y}), b = view_.heights({way.points[i].x, way.points[i].y});
                const Point edge{b.x - a.x, b.y - a.y};
                const float t = std::clamp(((at.x - a.x) * edge.x + (at.y - a.y) * edge.y) / std::max(edge.x * edge.x + edge.y * edge.y, 1e-6f), 0.0f, 1.0f);
                const float d = distance(at, {a.x + edge.x * t, a.y + edge.y * t});
                if (d > kOnTheWay * unit_ || (found && d >= found->distance)) continue;
                const auto first = std::find(way.from.begin(), way.from.end(), way.from[i]) - way.from.begin(), steps = std::count(way.from.begin(), way.from.end(), way.from[i]) - 1;
                found = Found{{c, way.from[i]}, (static_cast<float>(static_cast<std::ptrdiff_t>(i) - 1 - first) + t) / static_cast<float>(steps), d};
            }
        }
        std::optional<NodePlace> added;
        changeOnce([&](Path& path, Micros) {
            if (found) {
                added = edit::insertNode(path, found->after, std::clamp(found->part, 0.02f, 0.98f));
                return;
            }
            const Point way = view_.inverse({at.x - view_.middle.x, at.y - view_.middle.y});
            const NodePlace after = chosen_.empty() ? NodePlace{contour_, path[contour_].nodes.size() - 1} : *chosen_.begin();
            added = edit::addNode(path, after, {way.x, way.y});
        });
        if (added) choose(*added);
        else session().say("This form cannot have more points");
    }

    // ---------------------------------------------------------------- a finger that moves

    void take(Point at) {
        held_.reset();
        heldHandle_.reset();
        box_.reset();
        slip_ = kSlipsChosen * unit_;
        slipped_ = {};
        if (adds_) return;
        // Locked, a finger that slips changes nothing: it chooses, or draws a box.
        if (preferences().get().pointLock) {
            if (const auto place = nearestNode(at)) choose(*place);
            else beginBox(at);
            return;
        }
        if (chosen_.size() <= 2) {
            float nearest = kReach * unit_;
            for (const NodePlace place : chosen_) {
                for (const Handle handle : {Handle::In, Handle::Out}) {
                    const float d = distance(at, handlePlace(view_, place, handle));
                    if (!hasHandle(place, handle) || d >= nearest) continue;
                    nearest = d;
                    held_ = place;
                    heldHandle_ = handle;
                }
                if (heldHandle_ && distance(at, nodePlace(view_, place)) < nearest) {
                    held_ = place;
                    heldHandle_.reset();
                    nearest = distance(at, nodePlace(view_, place));
                }
            }
        }
        if (held_) {
            if (!heldHandle_) {
                start_ = placeOf(*held_);
            } else {
                const Node& node = nodeAt(*held_);
                const bool isOut = *heldHandle_ == Handle::Out;
                start_ = {(isOut ? node.outX : node.inX).at(local()), (isOut ? node.outY : node.inY).at(local())};
            }
            return;
        }
        held_ = nearestNode(at);
        if (held_) {
            if (!chosen_.contains(*held_)) {
                choose(*held_);
                slip_ = kSlips * unit_;
            }
            start_ = placeOf(*held_);
        } else {
            beginBox(at);
        }
    }

    void beginBox(Point at) {
        box_ = Rect{at.x, at.y, 0, 0};
        corner_ = at;
    }

    void drag(Point at, Point delta) {
        if (box_) {
            box_ = Rect{std::min(at.x, corner_.x), std::min(at.y, corner_.y), std::fabs(at.x - corner_.x), std::fabs(at.y - corner_.y)};
            return;
        }
        if (!held_ || !edit::exists(path(), *held_)) return;
        // Whoever only wants to choose a point does not move it. It begins where it lies, without a jump.
        if (slip_ > 0) {
            if (std::hypot(delta.x, delta.y) < slip_) return;
            slip_ = 0;
            slipped_ = delta;
        }
        delta = {delta.x - slipped_.x, delta.y - slipped_.y};
        if (heldHandle_) {
            const Point way = view_.inverse(delta);
            timeline::Point end{start_.x + way.x, start_.y + way.y};
            if (preferences().get().pointSnapping) end = edit::snapHandle(end, half());
            change("move handle", [&](Path& path, Micros time) { edit::moveHandle(path, *held_, *heldHandle_, time, end, half()); });
            return;
        }
        const Point way = view_.inverse(delta);
        moveTo(*held_, {start_.x + way.x, start_.y + way.y}, kSticks);
    }

    void letGo() {
        if (box_) {
            chosen_.clear();
            for (size_t c = 0; c < path().size(); c++) {
                for (size_t i = 0; i < path()[c].nodes.size(); i++) {
                    if (box_->contains(nodePlace(view_, {c, i}))) chosen_.insert({c, i});
                }
            }
            if (!chosen_.empty()) contour_ = chosen_.begin()->contour;
        }
        box_.reset();
        held_.reset();
        heldHandle_.reset();
        guides_ = {};
        session().release();
    }

    const Formed& formed_;
    std::set<NodePlace> chosen_;
    size_t contour_ = 0;  // the one being worked on
    bool adds_ = false, contours_ = false;
    Scroll easings_, list_;
    float listLength_ = 0;
    View view_;
    Rect movie_;
    float unit_ = 1;
    // While a finger moves.
    std::optional<NodePlace> held_;
    std::optional<Handle> heldHandle_;
    std::optional<Rect> box_;
    Point corner_;
    float slip_ = 0;  // pixels until it moves something
    Point slipped_;
    timeline::Point start_;  // of the point or handle it holds
    edit::PointSnap guides_{};
};

}  // namespace

void editMaskPoints(Desk& desk) {
    const Clip* clip = desk.session().selected();
    if (clip != nullptr && kMask.path(const_cast<Clip&>(*clip)) != nullptr) desk.open(std::make_unique<PointPanel>(desk, kMask));
}

void editPoints(Desk& desk) {
    const auto open = [&desk, life = desk.session().life()] {
        if (life.expired()) return;
        if (const Status status = studio::toPath(desk.session()); !status.ok()) desk.session().say(status);
        else desk.open(std::make_unique<PointPanel>(desk, kShape));
    };
    const Clip* clip = desk.session().selected();
    if (clip == nullptr) return;
    if (clip->as<timeline::TextContent>() == nullptr) return open();
    desk.host().ask(Dialog::confirm("Convert to outline?", "The letters become a form with points to move. The text can then no longer be written. Undo brings it back.", "Convert", open));
}

}  // namespace kortavo::ui::panels
