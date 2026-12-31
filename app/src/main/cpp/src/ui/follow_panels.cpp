#include <algorithm>
#include <array>
#include <cmath>

#include "edit/pins.h"
#include "render/frame_plan.h"
#include "studio/following.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::ClipId;
using timeline::Target;
using timeline::TargetId;

constexpr float kFirstHeight = 0.24f, kSmallestBox = 0.03f, kLargestBox = 1;
constexpr float kHandle = 22;
constexpr Micros kTrail = kSecond * 3 / 2, kTrailStep = kSecond / 30;
constexpr std::string_view kNew = "New";

// ---------------------------------------------------------------- the target

// A box over the video, which is put on what is to be followed. Whatever clip is selected stays so: the video is shown
// behind the layer that asked for a target.
class TargetPanel final : public Panel {
public:
    TargetPanel(Desk& desk, ClipId video, ClipId layer) : Panel(desk), video_(video), layer_(layer), selected_(desk.session().selection()) {
        session().pause();
        if (const auto ground = this->ground()) {
            const auto [x, y] = ground->inPicture(0, 0);
            box_.x = std::clamp(x, -aspect() / 2, aspect() / 2);
            box_.y = std::clamp(y, -0.5f, 0.5f);
        }
        box_.width = box_.height = kFirstHeight;
        if (layer == ClipId::None && !targets().empty()) choose(targets().front().id);
    }

    std::string_view title() const override { return "Track something in the video"; }
    float height() const override { return 190; }
    bool leavesLayers() const override { return true; }
    bool stillFits() const override { return session().selection() == selected_ && session().project().clip(video_) != nullptr && asset() != nullptr; }

    void update() override {
        if (target_ != TargetId::None && session().project().target(target_) == nullptr) choose(TargetId::None);
        // What was moved by hand belongs to one picture.
        if (const Micros now = moment(); now != moment_) {
            moment_ = now;
            if (target_ != TargetId::None) moved_ = false;
        }
    }

    void draw(Painter& p, Rect rect) override {
        std::vector<std::string_view> names{kNew};
        int current = 0;
        for (const Target& target : targets()) {
            if (target.id == target_) current = static_cast<int>(names.size());
            names.push_back(target.name);
        }
        p.chips(rect.cutTop(p.u(34)), names, current, chips_, [this](int i) {
            const auto number = static_cast<size_t>(i);
            if (number <= targets().size()) choose(number == 0 ? TargetId::None : targets()[number - 1].id);
        });
        rect.cutTop(p.u(6));
        const bool isNew = target_ == TargetId::None;
        p.paragraph(rect.cutTop(p.u(44)),
                    !isShown()  ? "The playhead is not over this video."
                    : isNew     ? "Put the box over a face, a hand or a thing, at a moment where it is seen well. Two fingers or the corner change its size."
                                : "Where it slips off, stop, put the box back in its place and correct it from there on.",
                    Font::Small, color::muted);
        rect.cutTop(p.u(6));
        Rect row = rect.cutTop(p.u(40));
        if (!isNew) {
            p.iconButton(row.cutRight(p.u(40)), Icon::Delete, [this] { remove(); }, color::danger);
            p.iconButton(row.cutRight(p.u(40)), Icon::Edit, [this] { rename(); });
            row.cutRight(p.u(6));
        }
        if (isShown()) p.button(row, isNew ? "Track it" : "Correct from here", [this] { start(); }, ButtonStyle::Accent, Icon::Track);
    }

    void drawOver(Painter& p, const Rect& movie) override {
        const auto ground = this->ground();
        if (!ground || !isShown()) return;
        const engine::Area box = shownBox();
        const auto screen = [&](float x, float y) {
            const timeline::Spot at = ground->placed({x, y});
            return Point{movie.center().x + at.x * movie.h, movie.center().y + at.y * movie.h};
        };
        drawTrail(p, screen);
        const float w = box.width / 2, h = box.height / 2;
        const std::array corners{screen(box.x - w, box.y - h), screen(box.x + w, box.y - h), screen(box.x + w, box.y + h), screen(box.x - w, box.y + h)};
        const bool lost = target_ != TargetId::None && !moved_ && !shownSpot().seen;
        for (const auto& [ink, thickness] : {std::pair{color::dim, 4.0f}, std::pair{lost ? color::marker : color::key, 2.0f}}) {
            for (size_t i = 0; i < corners.size(); i++) p.canvas.line(corners[i], corners[(i + 1) % corners.size()], ink, p.u(thickness));
        }
        const Point middle = screen(box.x, box.y);
        p.canvas.fill({middle.x - p.u(2), middle.y - p.u(2), p.u(4), p.u(4)}, color::key, p.u(2));

        const auto inPicture = [movie, ground = *ground](Point at) { return ground.inPicture((at.x - movie.center().x) / movie.h, (at.y - movie.center().y) / movie.h); };
        p.onTouch(movie, [this, inPicture](Point at) {
            const auto [x, y] = inPicture(at);
            hold();
            place(x, y);
        });
        p.onDrag(movie, {.begin = [this](Point) { hold(); },
                         .move = [this, inPicture](Point at, Point delta) {
                             const auto to = inPicture(at), from = inPicture({at.x - delta.x, at.y - delta.y});
                             place(start_.x + to.x - from.x, start_.y + to.y - from.y);
                         },
                         .end = {}});
        const float side = p.u(kHandle);
        const Rect handle{std::clamp(corners[2].x, movie.x + side / 2, std::max(movie.right() - side / 2, movie.x + side / 2)) - side / 2,
                          std::clamp(corners[2].y, movie.y + side / 2, std::max(movie.bottom() - side / 2, movie.y + side / 2)) - side / 2, side, side};
        p.canvas.fill(handle, color::onPicture, side / 2);
        p.icon(handle, Icon::Transform, kDark.background, 14);
        p.onDrag(handle.inset(-p.u(9), -p.u(9)), {.begin = [this](Point) { hold(); },
                                                 .move = [this, inPicture](Point at, Point) {
                                                     const auto [x, y] = inPicture(at);
                                                     resize(2 * std::fabs(x - start_.x), 2 * std::fabs(y - start_.y));
                                                 },
                                                 .end = {}});
        p.touch.onPinch(movie, {.move = [this](const Pinch& pinch) {
                                    hold();
                                    resize(start_.width * pinch.scale, start_.height * pinch.scale);
                                },
                                .end = {}});
    }

private:
    const timeline::Asset* asset() const {
        const Clip* clip = session().project().clip(video_);
        const auto* media = clip == nullptr ? nullptr : clip->as<timeline::MediaContent>();
        return media == nullptr ? nullptr : session().project().asset(media->asset);
    }
    const std::vector<Target>& targets() const { return asset()->targets; }
    float aspect() const { return static_cast<float>(std::max(asset()->width, 1)) / static_cast<float>(std::max(asset()->height, 1)); }
    bool isShown() const { return session().project().clip(video_)->covers(session().playhead()); }
    Micros moment() const { return studio::shownMoment(session(), *session().project().clip(video_)); }
    std::optional<render::Ground> ground() const { return render::groundAt(session().project(), *session().project().clip(video_), session().playhead()); }

    timeline::Spot shownSpot() const { return render::spotAt(*session().project().target(target_)->path, moment(), 0); }
    engine::Area shownBox() const {
        const Target* target = session().project().target(target_);
        if (target == nullptr || moved_) return box_;
        const timeline::Spot spot = shownSpot();
        return {spot.x, spot.y, target->width * spot.size, target->height * spot.size};
    }

    void drawTrail(Painter& p, const std::function<Point(float, float)>& screen) const {
        const Target* target = session().project().target(target_);
        if (target == nullptr) return;
        std::optional<Point> before;
        for (Micros at = moment() - kTrail; at <= moment() + kTrail; at += kTrailStep) {
            const timeline::Spot spot = render::spotAt(*target->path, at, 0);
            const Point now = screen(spot.x, spot.y);
            if (before) p.canvas.line(*before, now, color::key.withAlpha(spot.seen ? 0.8f : 0.25f), p.u(1.4f));
            before = now;
        }
    }

    // A finger begins with the box as it is shown.
    void hold() {
        start_ = box_ = shownBox();
        moved_ = true;
    }
    void place(float x, float y) {
        box_.x = std::clamp(x, -aspect() / 2, aspect() / 2);
        box_.y = std::clamp(y, -0.5f, 0.5f);
    }
    void resize(float width, float height) {
        // The box of a target keeps its shape: only its size is known from picture to picture.
        if (const Target* target = session().project().target(target_)) {
            const float shape = target->width / std::max(target->height, 1e-3f);
            height = std::max(height, width / shape);
            width = height * shape;
        }
        const float by = std::max({kSmallestBox / std::max(std::min(width, height), 1e-4f), 1.0f});
        box_.width = std::min(target_ == TargetId::None ? std::max(width, kSmallestBox) : width * by, kLargestBox * std::max(aspect(), 1.0f));
        box_.height = std::min(target_ == TargetId::None ? std::max(height, kSmallestBox) : height * by, kLargestBox);
    }

    void choose(TargetId target) {
        if (target == TargetId::None && target_ != TargetId::None && session().project().target(target_) != nullptr) box_ = shownBox();
        target_ = target;
        moved_ = false;
    }

    void start() {
        box_ = shownBox();
        studio::follow(session(), host().worker(), {video_, box_, target_, target_ == TargetId::None ? layer_ : ClipId::None}, [this, &desk = desk_, layer = layer_, isNew = target_ == TargetId::None, alive = std::weak_ptr<const int>(alive_)](TargetId found) {
            if (alive.expired()) return;
            if (layer != ClipId::None && isNew) desk.open(follow(desk));
            else choose(found);
        });
    }

    void rename() {
        const Target* target = session().project().target(target_);
        if (target == nullptr) return;
        host().ask(Dialog::prompt("Name of the target", target->name, "Rename", [&session = session(), life = session().life(), id = target_](const std::string& name) {
            if (life.expired() || name.empty()) return;
            session.change([&](timeline::Project& project) {
                for (timeline::Asset& asset : project.assets) {
                    for (Target& target : asset.targets) {
                        if (target.id == id) target.name = name;
                    }
                }
            });
        }));
    }

    void remove() {
        session().change([id = target_](timeline::Project& project) { edit::removeTarget(project, id); });
        choose(TargetId::None);
    }

    ClipId video_, layer_, selected_;
    TargetId target_ = TargetId::None;  // none: a new one
    engine::Area box_, start_;
    bool moved_ = false;  // the box is not where the target is
    Micros moment_ = -1;
    Scroll chips_;
    std::shared_ptr<const int> alive_ = std::make_shared<const int>(0);
};

// ---------------------------------------------------------------- the layer that goes along

class FollowPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Pin to something in the video"; }
    float height() const override { return clip().pin ? 330 : 190; }

    std::function<void()> forAll() override {
        const timeline::Track* track = session().project().trackOf(clip().id);
        if (track == nullptr || track->kind != timeline::TrackKind::Caption) return {};
        return [this] {
            studio::pinWholeTrack(session(), clip().id);
            session().say(std::string(clip().pin ? "All captions go along with it" : "All captions stay in their place"));
        };
    }

    void draw(Painter& p, Rect rect) override {
        const timeline::Pin& pin = clip().pin;
        const std::vector<studio::Offer> offers = studio::targetsFor(session().project(), clip().id);
        std::vector<std::string_view> names{"None"};
        int current = pin ? -1 : 0;
        for (const studio::Offer& offer : offers) {
            if (offer.target == pin.target) current = static_cast<int>(names.size());
            names.push_back(offer.name);
        }
        p.chips(rect.cutTop(p.u(34)), names, current, chips_, [this, offers](int i) {
            const ClipId id = clip().id;
            if (i == 0) studio::unpin(session(), id);
            else studio::pinTo(session(), id, offers[static_cast<size_t>(i) - 1].target, offers[static_cast<size_t>(i) - 1].video);
        });
        rect.cutTop(p.u(6));
        p.button(rect.cutTop(p.u(38)), "Track something new", [this] { trackNew(); }, pin ? ButtonStyle::Plain : ButtonStyle::Accent, Icon::Track);
        rect.cutTop(p.u(6));
        if (!pin) {
            p.paragraph(rect.cutTop(p.u(44)), "The layer goes along with a face or a thing that moves in a video. It stays where you put it beside it, and can still be moved and animated.", Font::Small, color::muted);
            return;
        }
        Rect buttons = rect.cutBottom(p.u(36));
        rect.cutBottom(p.u(6));
        const Rect left = buttons.cutLeft((buttons.w - p.u(8)) / 2);
        buttons.cutLeft(p.u(8));
        p.button(left, "Put on it", [this] { studio::putOnTarget(session(), clip().id); }, ButtonStyle::Plain, Icon::Pin);
        p.button(buttons, "To keyframes", [this] { studio::turnPinIntoKeys(session(), clip().id); }, ButtonStyle::Plain, Icon::Keyframe);
        Column rows(p, rect, scroll_, length_);
        toggle(p, rows.row(), "Position", pin.place, change([](timeline::Pin& to) { to.place = !to.place; }));
        toggle(p, rows.row(), "Size", pin.size, change([](timeline::Pin& to) { to.size = !to.size; }));
        toggle(p, rows.row(), "Rotation", pin.turn, change([](timeline::Pin& to) { to.turn = !to.turn; }));
        toggle(p, rows.row(), "Hide while it is out of sight", pin.hides, change([](timeline::Pin& to) { to.hides = !to.hides; }));
        tune(p, rows.row(), "Smooth", pin.calm, {0, 1, 0.2f}, percent(pin.calm), [](Clip& c, Micros, float to) { c.pin.calm = to; });
    }

private:
    // Switched on or off, it does not jump: what it takes from the target counts from now on.
    std::function<void(Clip&)> change(void (*how)(timeline::Pin&)) const {
        const Micros time = clip().start + local();
        const auto now = render::targetAt(session().project(), clip().pin.target, clip().pin.clip, time, clip().pin.calm);
        const timeline::Carry carry = render::carryAt(session().project(), clip(), time);
        return [how, now, carry](Clip& c) {
            if (now) edit::pin(c, c.pin.target, c.pin.clip, *now, carry);
            how(c.pin);
        };
    }

    void trackNew() {
        const ClipId video = studio::videoBehind(session(), clip().id);
        if (video == ClipId::None) return session().say(std::string("Go to a moment where a video is seen behind this layer"));
        desk_.open(target(desk_, video, clip().id));
    }

    Scroll chips_, scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr follow(Desk& desk) { return std::make_unique<FollowPanel>(desk); }
PanelPtr target(Desk& desk, ClipId video, ClipId layer) { return std::make_unique<TargetPanel>(desk, video, layer); }

}  // namespace kortavo::ui::panels
