#include <cmath>

#include "check.h"
#include "edit/groups.h"
#include "edit/operations.h"
#include "edit/pins.h"
#include "edit/reversal.h"
#include "engine/target_follower.h"
#include "fakes.h"
#include "render/frame_plan.h"
#include "studio/following.h"

using namespace kortavo;
using engine::Area;
using engine::GrayPicture;
using timeline::Clip;
using timeline::ClipId;
using timeline::Spot;
using timeline::TargetId;

namespace {

constexpr int kWidth = 320, kHeight = 180;

struct Ball {
    double x = 0, y = 0, size = 1, turn = 0;  // pixels from the middle, and radians
    bool hidden = false;
};

// A ball with a pattern of its own before a wall with another one.
GrayPicture pictureOf(const Ball& ball) {
    GrayPicture picture{kWidth, kHeight, {}};
    for (int row = 0; row < kHeight; row++) {
        for (int column = 0; column < kWidth; column++) {
            const double x = column - (kWidth - 1) / 2.0, y = row - (kHeight - 1) / 2.0, dx = x - ball.x, dy = y - ball.y;
            double light = 110 + 35 * std::sin(x / 9 + y / 15) * std::cos(y / 8) + 12 * std::cos(x / 4.0 - y / 5.0);
            if (!ball.hidden && std::hypot(dx, dy) < 26 * ball.size) {
                const double px = (dx * std::cos(ball.turn) + dy * std::sin(ball.turn)) / ball.size, py = (-dx * std::sin(ball.turn) + dy * std::cos(ball.turn)) / ball.size;
                light = 130 + 60 * std::sin(px / 4.5) * std::cos(py / 6) + 45 * std::sin(px / 11 - py / 7);
            }
            picture.light.push_back(static_cast<float>(light));
        }
    }
    return picture;
}

constexpr Area kBox{0, 0, 52.0f / kHeight, 52.0f / kHeight};

double away(const Spot& spot, const Ball& ball) { return std::hypot(spot.x * kHeight - ball.x, spot.y * kHeight - ball.y); }
bool near(float a, float b, float by = 1e-3f) { return std::fabs(a - b) < by; }

// The video shows the ball going to the right by 40 pixels a second.
Ball ballAt(Micros time) { return {-60 + 40 * toSeconds(time), 10 * std::sin(toSeconds(time) * 3)}; }

class BallGraphics final : public engine::Graphics {
public:
    std::unique_ptr<render::FramePainter> makePainter() override { return nullptr; }
    std::unique_ptr<engine::OffscreenPainter> makeOffscreen() override {
        struct Painter final : engine::OffscreenPainter {
            Pixels paint(const render::FramePlan& plan, media::FrameProvider& frames, int, int) override {
                const render::NeededFrame needed = render::neededFrames(plan).front();
                (void)frames.frame(needed.clip, needed.source.asset, needed.source.time);
                const GrayPicture picture = pictureOf(ballAt(needed.source.time));
                Pixels pixels = Pixels::blank(kWidth, kHeight);
                for (size_t i = 0; i < picture.light.size(); i++) std::fill_n(pixels.rgba.begin() + static_cast<std::ptrdiff_t>(i * 4), 3, static_cast<uint8_t>(picture.light[i]));
                return pixels;
            }
        };
        return std::make_unique<Painter>();
    }
    std::string name() const override { return "Balls"; }
};

// A video in which something goes from the middle to the right, one height in 10 s, and a text over it.
struct Pinned {
    timeline::Project project;
    timeline::AssetId file;
    ClipId video, text;
    TargetId target;

    explicit Pinned(const std::function<Spot(int)>& way = [](int i) { return Spot{static_cast<float>(i) / 300, 0}; }) {
        project.canvas.ratioWidth = 16;
        project.canvas.ratioHeight = 9;
        file = edit::addAsset(project, samples::video());
        video = edit::insertIntoMain(project, file, 0);
        text = edit::addClip(project, timeline::TextContent{.text = "hello"}, 0, 10 * kSecond);
        timeline::TargetPath path;
        for (int i = 0; i <= 300; i++) path.spots.push_back(way(i));
        target = edit::addTarget(project, file, 0.2f, 0.2f, path);
        clip().look.transform.y = -0.25f;
    }
    Clip& clip() { return *project.clip(text); }
    void pinAt(Micros time) {
        const auto now = render::targetAt(project, target, video, time, 0);
        CHECK(now.has_value());
        clip().pin.calm = 0;
        edit::pin(clip(), target, video, *now, render::carryAt(project, clip(), time));
    }
    render::Layer seen(Micros time) const {
        const render::FramePlan plan = render::planFrame(project, time);
        for (const render::Step& step : plan.steps) {
            if (const auto* draw = std::get_if<render::DrawLayer>(&step); draw != nullptr && draw->layer.clip == text) return draw->layer;
        }
        return {};
    }
};

}  // namespace

// ---------------------------------------------------------------- finding it

TEST(what_is_in_the_box_is_followed_while_it_moves_turns_and_grows) {
    engine::TargetFollower follower(pictureOf({}), kBox);
    CHECK(follower.canFollow());
    Spot spot;
    Ball ball;
    for (int i = 1; i <= 60; i++) {
        ball = {i * 1.5, 20 * std::sin(i / 12.0), 1 + i / 150.0, i / 100.0};
        spot = follower.next(pictureOf(ball));
        CHECK(spot.seen && away(spot, ball) < 1);
    }
    CHECK(near(static_cast<float>(ball.size), spot.size, 0.05f));
    CHECK(near(static_cast<float>(ball.turn * 180 / 3.14159265), spot.turn, 3));
}

TEST(what_was_hidden_is_found_again) {
    engine::TargetFollower follower(pictureOf({}), kBox);
    CHECK(follower.next(pictureOf({4, 0})).seen);
    for (int i = 0; i < 10; i++) {
        const Spot spot = follower.next(pictureOf({.hidden = true}));
        CHECK(!spot.seen && away(spot, {4, 0}) < 1);  // where it was last
    }
    const Ball there{45, -20};
    Spot spot;
    for (int i = 0; i < 5; i++) spot = follower.next(pictureOf(there));
    CHECK(spot.seen && away(spot, there) < 1);
}

TEST(a_bare_wall_cannot_be_followed) {
    GrayPicture wall{kWidth, kHeight, std::vector<float>(static_cast<size_t>(kWidth * kHeight), 128)};
    CHECK(!engine::TargetFollower(wall, kBox).canFollow());
}

TEST(a_video_is_followed_from_its_middle_both_ways_and_the_layer_is_pinned) {
    fakes::Device device;
    BallGraphics graphics;
    studio::Tools tools{device.library, device.writers, graphics, device.output, device.recorder, device.store, device.templates, device.phone, device.preferences, device.shelf, device.backdropStyles, device.fonts, {}, [] {}};
    studio::Worker worker(tools.wake);
    Pinned movie;
    edit::removeTarget(movie.project, movie.target);
    CHECK(edit::split(movie.project, movie.video, 4 * kSecond).ok());
    studio::Session session(tools, "p", movie.project);
    session.seek(2 * kSecond);
    CHECK(studio::videoBehind(session, movie.text) == movie.video);
    const Ball ball = ballAt(2 * kSecond);
    TargetId found = TargetId::None;
    const Area area{static_cast<float>(ball.x / kHeight), static_cast<float>(ball.y / kHeight), kBox.width, kBox.height};
    studio::follow(session, worker, {movie.video, area, TargetId::None, movie.text}, [&](TargetId target) { found = target; });
    fakes::finish(worker);
    const timeline::Target* target = session.project().target(found);
    CHECK(target != nullptr);
    if (target == nullptr) return;
    CHECK(target->path->from < kSecond / 10 && target->path->end() > 39 * kSecond / 10 && target->path->end() <= 4 * kSecond);  // only what the clip uses
    for (const Micros time : {Micros{0}, kSecond, 3 * kSecond, 39 * kSecond / 10}) {
        const Micros step = target->path->step;
        CHECK(away(render::spotAt(*target->path, time, 0), ballAt(target->path->from + (time - target->path->from) / step * step)) < 2);
    }
    CHECK(session.project().clip(movie.text)->pin.target == found);

    // Corrected from a moment on, what was before stays.
    const timeline::Spot early = render::spotAt(*target->path, kSecond, 0);
    session.seek(3 * kSecond);
    const Ball later = ballAt(3 * kSecond);
    studio::follow(session, worker, {movie.video, {static_cast<float>((later.x + 5) / kHeight), static_cast<float>(later.y / kHeight), kBox.width, kBox.height}, found, ClipId::None});
    fakes::finish(worker);
    target = session.project().target(found);
    CHECK(away(render::spotAt(*target->path, kSecond, 0), {early.x * kHeight, early.y * kHeight}) < 2);
    const Spot corrected = render::spotAt(*target->path, 7 * kSecond / 2, 0);
    CHECK(corrected.x * kHeight - ballAt(7 * kSecond / 2).x > 3);
    session.undo();
    session.undo();
    CHECK(session.project().target(found) == nullptr && !session.project().clip(movie.text)->pin);
}

// ---------------------------------------------------------------- going along

TEST(a_pinned_text_stays_beside_its_target) {
    Pinned s;
    s.pinAt(3 * kSecond);
    CHECK(near(0, s.seen(3 * kSecond).x) && near(-0.25f, s.seen(3 * kSecond).y));  // nothing jumps
    CHECK(near(0.3f, s.seen(6 * kSecond).x) && near(-0.3f, s.seen(0).x));
    s.clip().look.transform.x = 0.1f;  // its own numbers still count
    CHECK(near(0.4f, s.seen(6 * kSecond).x));
    s.project.clip(s.video)->look.transform.scale = 2.0f;  // and what is done to the video
    CHECK(near(0.1f + 2 * 0.6f - 0.3f, s.seen(6 * kSecond).x));
    s.project.clip(s.video)->look.transform.flipX = true;
    CHECK(near(0.1f - 2 * 0.6f - 0.3f, s.seen(6 * kSecond).x));
}

TEST(size_and_rotation_are_taken_only_when_asked) {
    Pinned s([](int i) { return Spot{0, 0, 1 + static_cast<float>(i) / 300, static_cast<float>(i) * 0.3f}; });
    s.pinAt(0);
    CHECK(near(1, s.seen(5 * kSecond).scale) && near(0, s.seen(5 * kSecond).rotation) && near(-0.25f, s.seen(5 * kSecond).y));
    s.clip().pin.size = true;
    CHECK(near(1.5f, s.seen(5 * kSecond).scale, 0.01f) && near(-0.375f, s.seen(5 * kSecond).y, 0.005f));
    s.clip().pin.turn = true;
    const render::Layer turned = s.seen(5 * kSecond);
    CHECK(near(45, turned.rotation, 0.5f) && turned.x > 0.25f && near(turned.x, -turned.y, 0.01f));
}

TEST(a_layer_hides_with_its_target_when_asked) {
    Pinned s([](int i) { return Spot{0, 0, 1, 0, i < 150}; });
    s.pinAt(0);
    CHECK(near(1, s.seen(7 * kSecond).opacity));
    s.clip().pin.hides = true;
    CHECK(near(1, s.seen(2 * kSecond).opacity) && near(0, s.seen(7 * kSecond).opacity));
}

TEST(cuts_speed_and_the_other_direction_change_nothing_about_a_pin) {
    Pinned s;
    s.pinAt(0);
    CHECK(edit::split(s.project, s.video, 4 * kSecond).ok());
    CHECK(near(0.6f, s.seen(6 * kSecond).x));
    s.project.clip(s.video)->as<timeline::MediaContent>()->speed = 2;
    CHECK(near(0.6f, s.seen(3 * kSecond).x));

    Pinned r;
    r.pinAt(0);
    timeline::Asset back = samples::video("back.mp4");
    back.reversedOf = r.file;
    const auto reversed = edit::addAsset(r.project, back);
    CHECK(edit::turnAround(r.project, r.video, reversed).ok());
    CHECK(near(0.7f, r.seen(3 * kSecond).x, 0.01f));
}

TEST(without_its_video_a_pinned_layer_stays_where_it_was_put) {
    Pinned s;
    s.pinAt(3 * kSecond);
    edit::remove(s.project, s.video);
    CHECK(near(0, s.seen(8 * kSecond).x) && near(-0.25f, s.seen(8 * kSecond).y));
}

TEST(pins_that_go_round_in_circles_end) {
    Pinned s;
    s.project.clip(s.video)->pin = {.target = s.target};
    s.pinAt(0);
    CHECK(std::isfinite(s.seen(5 * kSecond).x));
}

TEST(a_loose_layer_stays_where_it_is_seen) {
    Pinned s;
    s.pinAt(0);
    s.clip().pin.size = true;
    const Micros time = 5 * kSecond;
    const render::Layer before = s.seen(time);
    edit::unpin(s.clip(), render::carryAt(s.project, s.clip(), time));
    CHECK(!s.clip().pin);
    CHECK(near(before.x, s.seen(time).x) && near(before.y, s.seen(time).y) && near(before.x, s.seen(0).x));
}

TEST(a_pin_becomes_keyframes_that_look_the_same) {
    Pinned s([](int i) { return Spot{0.2f * std::sin(static_cast<float>(i) / 30), static_cast<float>(i) / 1000, 1 + static_cast<float>(i) / 600, static_cast<float>(i)}; });
    s.pinAt(kSecond);
    s.clip().pin.size = s.clip().pin.turn = true;
    const timeline::Project before = s.project;
    const Clip& pinned = *before.clip(s.text);
    edit::turnIntoKeys(s.clip(), [&](Micros local) { return render::carryAt(before, pinned, pinned.start + local); });
    CHECK(!s.clip().pin && s.clip().look.transform.x.isAnimated());
    Pinned old = s;
    old.project = before;
    for (Micros time = 0; time < 10 * kSecond; time += 700'000) {
        const render::Layer a = old.seen(time), b = s.seen(time);
        CHECK(near(a.x, b.x, 0.01f) && near(a.y, b.y, 0.01f) && near(a.scale, b.scale, 0.01f) && near(0, std::remainder(a.rotation - b.rotation, 360.0f), 3));
    }
}

TEST(a_pin_goes_into_a_group_and_out_again) {
    Pinned s;
    s.pinAt(0);
    ClipId group = ClipId::None;
    CHECK(edit::makeGroup(s.project, {s.video, s.text}, "Group 1", &group).ok());
    timeline::Transform& all = s.project.clip(group)->look.transform;
    all.x = 0.1f;
    all.scale = 0.5f;
    all.rotation = 90.0f;
    CHECK(edit::ungroup(s.project, group).ok());
    const render::Layer seen = s.seen(6 * kSecond);  // 0.6 to the right and 0.25 up, half as large and turned
    CHECK(near(0.1f + 0.125f, seen.x) && near(0.3f, seen.y));
}

TEST(a_target_that_is_deleted_leaves_no_pin) {
    Pinned s;
    s.pinAt(0);
    edit::removeTarget(s.project, s.target);
    CHECK(!s.clip().pin && s.project.target(s.target) == nullptr);
}

TEST(a_video_that_leans_and_is_stretched_takes_a_pinned_layer_along) {
    Pinned s;
    s.pinAt(0);
    timeline::Transform& video = s.project.clip(s.video)->look.transform;
    video.stretchX = 0.5f;
    CHECK(near(0.3f, s.seen(6 * kSecond).x));
    video.slantY = 45.0f;
    CHECK(near(0.3f, s.seen(6 * kSecond).x) && near(0.05f, s.seen(6 * kSecond).y));
}

TEST(a_pinned_layer_is_put_at_a_place_of_the_canvas) {
    Pinned s;
    s.pinAt(0);
    s.clip().pin.size = true;
    s.clip().pin.from.size = 0.5f;
    const timeline::Carry carry = render::carryAt(s.project, s.clip(), 6 * kSecond);
    const auto [x, y] = carry.own(0.1f, 0.2f);
    s.clip().look.transform.x = x;
    s.clip().look.transform.y = y;
    CHECK(near(0.1f, s.seen(6 * kSecond).x) && near(0.2f, s.seen(6 * kSecond).y));
}
