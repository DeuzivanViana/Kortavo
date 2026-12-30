#include <array>
#include <cmath>
#include <numbers>

#include "edit/operations.h"
#include "edit/pen.h"
#include "edit/point_snapping.h"
#include "ui/facts.h"
#include "ui/magnifier.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using edit::PenLine;
using edit::PenPoint;
using Place = timeline::Point;  // in canvas heights from the middle of the canvas

constexpr Micros kNewClip = 3 * kSecond;
constexpr Color kNewColor = Color::fromHex(0xF2EFE9), kUnderLine{0, 0, 0, 150};
constexpr float kReach = 14;                  // units: so near to a point, the cursor is on it
constexpr float kFingerReach = 24;            // and a finger
constexpr float kSticks = 5;                  // units, that a line pulls the cursor
constexpr float kPull = 12;                   // units a finger moves before it pulls a handle out
constexpr float kSlow = 0.3f, kQuick = 1.5f;  // of the way of the finger, the cursor goes: slow ones are exact
constexpr float kQuickAt = 14;                // units between two events of a quick finger
constexpr float kShortSide = 1080;            // pixels, in which places are told

float distance(Place a, Place b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Makes a shape point after point. A cursor on the preview, moved on a pad, says exactly where the next one goes; or a
// finger puts it there and pulls its handles out. From the second point on the shape is in the project.
class PenPanel final : public Panel {
public:
    explicit PenPanel(Desk& desk) : Panel(desk) {
        session().pause();
        session().select(timeline::ClipId::None);
    }

    std::string_view title() const override { return held_ ? "Moving a point" : "Point by point"; }
    float height() const override { return 366; }
    bool looksClosely() const override { return true; }

    bool onKey(Key key) override {
        if (key != Key::Delete && key != Key::Backspace) return false;
        removeLast();
        return true;
    }

    void draw(Painter& p, Rect rect) override {
        drawTools(p, rect.cutTop(p.u(38)));
        drawNumbers(p, rect.cutTop(p.u(24)));
        Rect buttons = rect.cutBottom(p.u(44));
        rect.cutBottom(p.u(6));
        drawButtons(p, buttons);
        if (preferences().get().pointLens) {
            drawLens(p, rect.cutLeft(std::min(rect.h, rect.w * 0.45f)));
            rect.cutLeft(p.u(8));
        }
        drawPad(p, rect);
    }

    void drawOver(Painter& p, const Rect& movie) override {
        movie_ = movie;
        unit_ = p.u(1);
        drawLine(p, 1, {}, {});
        drawCursor(p, onScreen(cursor_));
        p.onTouch(movie, [this](Point at) { touch(at); });
        p.onDrag(movie, {.begin = [this](Point at) { take(at); }, .move = [this](Point, Point delta) { pull(delta); }, .end = [this](Point) { letGo(); }});
    }

private:
    storage::PreferencesFile& preferences() const { return session().tools().preferences; }
    const timeline::Clip* clip() const { return session().project().clip(made_); }

    // As the project has it, so undo needs nothing from here. The first point waits alone for the second.
    PenLine line() const {
        if (clip() != nullptr) return edit::penLineOf(*clip());
        return first_ ? PenLine{{*first_}, false} : PenLine{};
    }

    void set(const std::string& what, PenLine line) {
        if (line.points.size() < 2) {
            first_ = line.points.empty() ? std::nullopt : std::optional(line.points.front());
            if (clip() != nullptr) session().change([this](timeline::Project& project) { edit::remove(project, made_); });
            made_ = timeline::ClipId::None;
            return;
        }
        first_ = line.points.front();
        if (clip() == nullptr) {
            session().change([&](timeline::Project& project) { made_ = edit::addPenLine(project, std::move(line), kNewColor, session().playhead(), kNewClip); });
            session().select(made_);
            return;
        }
        session().select(made_);
        session().tweak(what, [&](timeline::Clip& c, Micros) { edit::setPenLine(c, line); });
    }
    void setOnce(PenLine line) {
        set("pen", std::move(line));
        session().release();
    }

    // ---------------------------------------------------------------- places

    Point onScreen(Place at) const { return {movie_.center().x + at.x * movie_.h, movie_.center().y + at.y * movie_.h}; }
    Place inMovie(Point at) const { return {(at.x - movie_.center().x) / movie_.h, (at.y - movie_.center().y) / movie_.h}; }
    float inHeights(float units) const { return units * unit_ / std::max(movie_.h, 1.0f); }

    std::optional<size_t> pointNear(Place at, float units) const {
        std::optional<size_t> best;
        float nearest = inHeights(units);
        const PenLine now = line();
        for (size_t i = 0; i < now.points.size(); i++) {
            if (const float d = distance(now.points[i].at, at); d < nearest) {
                nearest = d;
                best = i;
            }
        }
        return best;
    }

    // Whether the cursor is where another point could go, away from the last one.
    bool leadsOn(const PenLine& now) const { return !now.points.empty() && !now.closed && !held_ && distance(now.points.back().at, cursor_) > 1e-4f; }

    // Where the cursor goes for `wanted`: onto a point, in line with others, on the grid.
    Place stick(Place wanted) {
        guides_ = {};
        const PenLine now = line();
        if (!held_) {
            if (const auto near = pointNear(wanted, kSticks)) return now.points[*near].at;
        }
        if (!preferences().get().pointSnapping) return wanted;
        std::vector<Place> others;
        for (size_t i = 0; i < now.points.size(); i++) {
            if (held_ != i) others.push_back(now.points[i].at);
        }
        guides_ = edit::snapPoint(others, wanted, {1, 1}, std::min(inHeights(kSticks), edit::kPointGrid / 2));
        return guides_.place;
    }

    void moveCursor(Place wanted) {
        const float across = session().project().canvas.aspect() / 2;
        free_ = {std::clamp(wanted.x, -across, across), std::clamp(wanted.y, -0.5f, 0.5f)};
        cursor_ = stick(free_);
        if (!held_) return;
        PenLine now = line();
        if (*held_ >= now.points.size()) return held_.reset();
        now.points[*held_].at = cursor_;
        set("pen", std::move(now));
    }

    // ---------------------------------------------------------------- points

    void put() {
        if (held_) {
            held_.reset();
            guides_ = {};
            return session().release();
        }
        PenLine now = line();
        const auto on = pointNear(cursor_, 1);
        if (on == size_t{0} && now.points.size() > 2 && !now.closed) return close();
        if (on) {
            held_ = on;  // the pad takes it along until the next tap
            return;
        }
        if (now.points.size() >= timeline::kMostNodes) return session().say("This form cannot have more points");
        now.points.push_back({cursor_, {}, {}, curved_});
        setOnce(std::move(now));
        guides_ = {};
    }

    void close() {
        PenLine now = line();
        if (now.points.size() < 3) return session().say("A closed form needs three points");
        now.closed = !now.closed;
        setOnce(std::move(now));
    }

    void removeLast() {
        PenLine now = line();
        if (now.points.empty()) return;
        const size_t which = held_ ? *held_ : now.points.size() - 1;
        held_.reset();
        now.points.erase(now.points.begin() + static_cast<std::ptrdiff_t>(which));
        if (now.points.size() < 3) now.closed = false;
        setOnce(std::move(now));
    }

    void finish() {
        desk_.closePanel();
        if (clip() == nullptr) return;
        session().select(made_);
        desk_.open(shape(desk_));
    }

    // ---------------------------------------------------------------- a finger on the picture

    void touch(Point at) {
        const Place place = inMovie(at);
        if (preferences().get().pointLock) return moveCursor(place);
        if (held_) return put();
        if (const auto near = pointNear(place, kFingerReach)) cursor_ = free_ = line().points[*near].at;
        else moveCursor(place);
        put();
    }

    // It begins on a point and takes that along; anywhere else it puts one there and pulls its handles out.
    void take(Point at) {
        pulls_.reset();
        if (preferences().get().pointLock) {
            start_ = free_ = cursor_;
            return;
        }
        const Place place = inMovie(at);
        held_ = pointNear(place, kFingerReach);
        if (held_) {
            start_ = free_ = cursor_ = line().points[*held_].at;
            return;
        }
        moveCursor(place);
        const size_t before = line().points.size();
        put();
        if (line().points.size() > before) pulls_ = before;
    }

    void pull(Point delta) {
        const Place way{delta.x / movie_.h, delta.y / movie_.h};
        if (!pulls_) return moveCursor({start_.x + way.x, start_.y + way.y});
        PenLine now = line();
        if (*pulls_ >= now.points.size() || std::hypot(delta.x, delta.y) < kPull * unit_) return;
        PenPoint& point = now.points[*pulls_];
        point.out = preferences().get().pointSnapping ? edit::snapHandle(way, {1, 1}) : way;
        point.in = {-point.out.x, -point.out.y};
        point.smooth = true;
        set("pen", std::move(now));
    }

    void letGo() {
        if (!preferences().get().pointLock) held_.reset();
        pulls_.reset();
        guides_ = {};
        session().release();
    }

    // ---------------------------------------------------------------- the panel

    void drawTools(Painter& p, Rect bar) {
        static constexpr std::array<std::string_view, 2> kKinds{"Corner", "Curve"};
        const auto option = [&](Icon icon, bool storage::Preferences::*member, std::string_view on, std::string_view off) {
            const bool now = preferences().get().*member;
            const Rect place = bar.cutRight(p.u(42));
            if (now) p.canvas.fill(place.centered(p.u(34)), color::raised, p.u(radius::medium));
            p.iconButton(place, icon, [this, member, says = std::string(now ? off : on)] {
                preferences().change([member](storage::Preferences& to) { to.*member = !(to.*member); });
                session().say(says);
            }, now ? color::accent : color::muted);
        };
        option(Icon::Search, &storage::Preferences::pointLens, "The magnifier is shown", "The magnifier is hidden");
        option(Icon::Magnet, &storage::Preferences::pointSnapping, "Points stick to the grid, the middle and each other", "Points go anywhere");
        option(preferences().get().pointLock ? Icon::Lock : Icon::Unlock, &storage::Preferences::pointLock, "Locked: a finger on the picture only moves the cursor", "A finger on the picture puts points and pulls curves");
        const PenLine now = line();
        const bool any = !now.points.empty();
        p.iconButton(bar.cutRight(p.u(42)), Icon::Delete, [this] { removeLast(); }, any ? color::danger : color::faint, any);
        p.chips(bar.inset(0, p.u(3)), kKinds, curved_ ? 1 : 0, kinds_, [this](int i) { curveNext(i == 1); });
    }

    // For the next points; and for the one that is held.
    void curveNext(bool curved) {
        curved_ = curved;
        PenLine now = line();
        if (!held_ || *held_ >= now.points.size()) return;
        now.points[*held_] = {now.points[*held_].at, {}, {}, curved};
        setOnce(std::move(now));
    }

    // For who works by numbers: where the cursor is, and the way from the last point to it.
    void drawNumbers(Painter& p, Rect rect) {
        const float aspect = session().project().canvas.aspect(), pixels = aspect >= 1 ? kShortSide : kShortSide / aspect;
        const PenLine now = line();
        const std::string count = std::to_string(now.points.size()) + (now.points.size() == 1 ? " point" : " points") + (now.closed ? ", closed" : "");
        p.label(rect.cutRight(p.u(112)), count, Font::Small, color::faint, Side::Right);
        std::string text = written("X %.0f   Y %.0f", (cursor_.x + aspect / 2) * pixels, (cursor_.y + 0.5f) * pixels);
        if (leadsOn(now)) {
            const Place last = now.points.back().at, way{cursor_.x - last.x, cursor_.y - last.y};
            text += written("    %.0f px at %.0f\u00B0", std::hypot(way.x, way.y) * pixels, std::atan2(-way.y, way.x) * 180 / std::numbers::pi_v<float>);
        }
        p.label(rect, text, Font::Small, color::muted);
    }

    void drawButtons(Painter& p, Rect rect) {
        const PenLine now = line();
        const float gap = p.u(8), width = (rect.w - 2 * gap) / 3;
        const auto on = pointNear(cursor_, 1);
        const bool closes = on == size_t{0} && now.points.size() > 2 && !now.closed;
        p.button(rect.cutLeft(width), now.closed ? "Open it" : "Close it", [this] { close(); }, ButtonStyle::Plain, now.closed ? Icon::Unlink : Icon::Link);
        rect.cutLeft(gap);
        p.button(rect.cutLeft(width), held_ ? "Drop" : closes ? "Close" : on ? "Take" : "Point", [this] { put(); }, ButtonStyle::Accent, held_ ? Icon::Check : on && !closes ? Icon::Transform : Icon::Add);
        rect.cutLeft(gap);
        p.button(rect, "Done", [this] { finish(); }, ButtonStyle::Plain, Icon::Check);
    }

    void drawPad(Painter& p, const Rect& rect) {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        const std::string_view hint = held_ ? "Swipe to move the point, tap to drop it" : line().points.empty() ? "Swipe here to move the cursor, tap to put a point where it is" : "Swipe: the cursor. Tap: a point. On a point, a tap takes it along; on the first one, it closes the form";
        p.paragraph(rect.inset(p.u(14), p.u(14)), hint, Font::Small, color::muted);
        p.onTap(rect, [this] { put(); });
        p.onDrag(rect, {.begin = [this](Point) {
                            last_ = {};
                            if (!held_) free_ = cursor_;
                        },
                        .move = [this](Point, Point delta) {
                            const Point step{delta.x - last_.x, delta.y - last_.y};
                            last_ = delta;
                            const float speed = std::min(std::hypot(step.x, step.y) / (kQuickAt * unit_), 1.0f), goes = kSlow + (kQuick - kSlow) * speed;
                            moveCursor({free_.x + step.x * goes / movie_.h, free_.y + step.y * goes / movie_.h});
                        },
                        .end = [this](Point) {
                            guides_ = {};
                            session().release();
                        }});
    }

    void drawLens(Painter& p, const Rect& rect) {
        const Point from = onScreen(cursor_);
        drawMagnifier(p, rect, session().stage().texture(), movie_, from, [&] {
            drawLine(p, kMagnified, from, rect.center());
            drawCursor(p, rect.center());
        });
    }

    // ---------------------------------------------------------------- pictures

    // `times` as large around `from`, which lies at `to`.
    void drawLine(Painter& p, float times, Point from, Point to) const {
        const auto place = [&](Place at) {
            const Point here = onScreen(at);
            return times == 1 ? here : Point{to.x + (here.x - from.x) * times, to.y + (here.y - from.y) * times};
        };
        constexpr float kFar = 2;  // canvas heights
        if (guides_.guideAcross) p.canvas.line(place({*guides_.guideAcross, -kFar}), place({*guides_.guideAcross, kFar}), color::accent, p.u(1));
        if (guides_.guideDown) p.canvas.line(place({-kFar, *guides_.guideDown}), place({kFar, *guides_.guideDown}), color::accent, p.u(1));

        const PenLine now = line();
        const size_t count = now.points.size();
        const auto draw = [&](const PenPoint& a, const PenPoint& b, Color ink) {
            constexpr int kSteps = 24;
            const bool straight = a.out == Place{} && b.in == Place{};
            Point before = place(a.at);
            for (int i = 1; i <= (straight ? 1 : kSteps); i++) {
                const float t = straight ? 1 : static_cast<float>(i) / kSteps, u = 1 - t;
                const float w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
                const Point next = place({w0 * a.at.x + w1 * (a.at.x + a.out.x) + w2 * (b.at.x + b.in.x) + w3 * b.at.x, w0 * a.at.y + w1 * (a.at.y + a.out.y) + w2 * (b.at.y + b.in.y) + w3 * b.at.y});
                p.canvas.line(before, next, kUnderLine, p.u(3));
                p.canvas.line(before, next, ink, p.u(1.5f));
                before = next;
            }
        };
        for (size_t i = 0; i + 1 < count + (now.closed ? 1 : 0); i++) draw(now.points[i], now.points[(i + 1) % count], color::accent);
        // Where the next one would lead.
        if (leadsOn(now) && !pulls_) draw(now.points.back(), {cursor_, {}, {}, false}, color::onPicture.withAlpha(0.6f));
        for (size_t i = 0; i < count; i++) {
            const PenPoint& point = now.points[i];
            const Point at = place(point.at);
            if (held_ == i || pulls_ == i) {
                for (const Place& handle : {point.in, point.out}) {
                    if (handle == Place{}) continue;
                    const Point end = place({point.at.x + handle.x, point.at.y + handle.y});
                    p.canvas.line(at, end, color::key, p.u(1.2f));
                    p.canvas.fill({end.x - p.u(4), end.y - p.u(4), p.u(8), p.u(8)}, color::key, p.u(4));
                }
            }
            const float side = p.u(i == 0 || held_ == i ? 9 : 6.5f), edge = p.u(1.2f);
            const Rect mark{at.x - side / 2, at.y - side / 2, side, side};
            p.canvas.fill(mark.inset(-edge, -edge), kUnderLine, point.smooth ? side : p.u(2.5f));
            p.canvas.fill(mark, held_ == i ? color::accent : i == 0 ? color::key : color::onPicture, point.smooth ? side / 2 : p.u(1.5f));
        }
    }

    // A cross with an open middle, which hides nothing of the place it points at.
    void drawCursor(Painter& p, Point at) const {
        const float from = p.u(5), to = p.u(17);
        for (const auto& [thickness, ink] : {std::pair{3.4f, kUnderLine}, std::pair{1.6f, held_ ? color::accent : color::onPicture}}) {
            for (const Point way : {Point{1, 0}, Point{-1, 0}, Point{0, 1}, Point{0, -1}}) p.canvas.line({at.x + way.x * from, at.y + way.y * from}, {at.x + way.x * to, at.y + way.y * to}, ink, p.u(thickness));
        }
        const float dot = p.u(2.4f);
        p.canvas.fill({at.x - dot / 2, at.y - dot / 2, dot, dot}, held_ ? color::accent : color::onPicture, dot / 2);
    }

    timeline::ClipId made_ = timeline::ClipId::None;
    std::optional<PenPoint> first_;
    std::optional<size_t> held_;   // the point the cursor takes along
    std::optional<size_t> pulls_;  // the one whose handles a finger pulls out
    Place cursor_{}, free_{};      // free: where it would be if nothing pulled it
    Place start_{};
    Point last_;
    bool curved_ = false;
    edit::PointSnap guides_{};
    Rect movie_;
    float unit_ = 1;
    Scroll kinds_;
};

}  // namespace

PanelPtr pen(Desk& desk) { return std::make_unique<PenPanel>(desk); }

}  // namespace kortavo::ui::panels
