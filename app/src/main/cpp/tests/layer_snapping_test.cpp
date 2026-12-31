#include <array>
#include <cmath>
#include <numbers>

#include "check.h"
#include "edit/groups.h"
#include "edit/layer_snapping.h"
#include "edit/operations.h"
#include "render/frame_painter.h"
#include "render/frame_plan.h"

using namespace kortavo;
using edit::Extent;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

// Where a corner of a layer is on the canvas.
timeline::Point cornerOf(const timeline::Project& project, timeline::ClipId clip, size_t corner, float width, float height) {
    for (const render::Step& step : render::planFrame(project, 0).steps) {
        const auto* drawn = std::get_if<render::DrawLayer>(&step);
        if (drawn == nullptr || drawn->layer.clip != clip) continue;
        const render::Layer& l = drawn->layer;
        const std::array<timeline::Point, 4> all = render::Outline{clip, l.x, l.y, width * l.scale * l.stretchX, height * l.scale * l.stretchY, l.rotation, 1, l.slant}.corners();
        return all[l.flipX ? corner ^ 1 : corner];
    }
    return {-100, -100};
}

}  // namespace

TEST(a_layer_snaps_with_its_middle_and_its_edges) {
    const std::array others{Extent{0.2f, 0.05f}};
    const std::vector<float> lines = edit::linesFor(0.6f, others, false);
    CHECK(near(-0.01f, edit::snapped({0.01f, 0.1f}, lines, 0.02f).by));     // the middle of the canvas
    CHECK_EQ(0.3f, *edit::snapped({0.21f, 0.095f}, lines, 0.015f).line);     // its right edge, sooner than the middle of the other
    CHECK_EQ(-0.3f, *edit::snapped({-0.19f, 0.1f}, lines, 0.02f).line);    // and its left one
    CHECK(near(0.15f, *edit::snapped({0.06f, 0.1f}, lines, 0.02f).line));  // the edge of the other
    CHECK(!edit::snapped({0.1f, 0.01f}, lines, 0.02f).line);
    CHECK_EQ(0.0f, edit::snapped({0.1f, 0.01f}, lines, 0.02f).by);
    CHECK_EQ(0.0f, *edit::snapped({0, 0.3f}, lines, 0.02f).line);  // as wide as the canvas: the middle says it
    CHECK(!edit::snapped({0.1f, 0}, {}, 0.02f).line);
    CHECK(near(0.1f, *edit::snapped({0.11f, 0}, edit::linesFor(0.6f, {}, true), 0.02f).line));
}

TEST(a_slanted_layer_is_found_where_it_is_seen) {
    const render::Outline plain{timeline::ClipId{1}, 0.1f, 0, 0.4f, 0.2f, 0}, slanted{timeline::ClipId{1}, 0.1f, 0, 0.4f, 0.2f, 0, 1, timeline::Slant::ofDegrees(45, 0)};
    CHECK(plain.contains({-0.09f, 0.09f}) && !slanted.contains({-0.09f, 0.09f}));  // its lower edge went to the right
    CHECK(!plain.contains({0.35f, 0.09f}) && slanted.contains({0.35f, 0.09f}));
    CHECK(near(slanted.corners()[2].x, 0.4f) && near(slanted.corners()[0].x, -0.2f));
    const timeline::Slant both = timeline::Slant::ofDegrees(45, 45);
    const auto [x, y] = both.place(0.3f, -0.2f);
    const auto [backX, backY] = both.undone(x, y);
    CHECK(near(0.3f, backX) && near(-0.2f, backY));
    const auto [across, down] = timeline::reachOf(0.4f, 0.2f, {}, 90);
    CHECK(near(0.1f, across) && near(0.2f, down));
}

TEST(what_comes_out_of_a_stretched_group_looks_the_same) {
    for (const bool mirrored : {false, true}) {
        timeline::Project project;
        const timeline::ClipId shape = edit::addClip(project, timeline::ShapeContent{}, 0, kSecond);
        timeline::Transform& own = project.clip(shape)->look.transform;
        own.x = 0.1f;
        own.y = -0.05f;
        own.rotation = 30.0f;
        own.stretchX = 1.5f;
        own.slantY = 10.0f;
        timeline::ClipId group = timeline::ClipId::None;
        CHECK(edit::makeGroup(project, {shape}, "Group 1", &group).ok());
        // Where the corner of the shape is in the group, and with that where the group puts it.
        const timeline::Point inside = [&] {
            timeline::Project alone;
            alone.tracks = project.clip(group)->as<timeline::GroupContent>()->tracks;
            return cornerOf(alone, shape, 1, 0.3f, 0.3f);
        }();
        timeline::Transform& t = project.clip(group)->look.transform;
        t.x = 0.2f;
        t.scale = 0.8f;
        t.stretchX = 1.4f;
        t.stretchY = 0.7f;
        t.slantX = 20.0f;
        t.rotation = -25.0f;
        t.flipX = mirrored;
        const float angle = -25 * std::numbers::pi_v<float> / 180;
        const auto [x, y] = timeline::Slant::ofDegrees(20, 0).place(inside.x * 0.8f * 1.4f * (mirrored ? -1.0f : 1.0f), inside.y * 0.8f * 0.7f);
        const timeline::Point wanted{0.2f + x * std::cos(angle) - y * std::sin(angle), x * std::sin(angle) + y * std::cos(angle)};
        CHECK(edit::ungroup(project, group).ok());
        const timeline::Point got = cornerOf(project, shape, 1, 0.3f, 0.3f);
        CHECK(near(wanted.x, got.x) && near(wanted.y, got.y));
    }
}
