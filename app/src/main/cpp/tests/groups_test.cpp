#include <cmath>

#include "audio/mixer.h"
#include "check.h"
#include "edit/groups.h"
#include "edit/operations.h"
#include "fakes.h"
#include "render/frame_plan.h"
#include "storage/project_json.h"
#include "studio/session.h"

using namespace kortavo;
using timeline::Clip;
using timeline::ClipId;
using timeline::GroupContent;
using timeline::Project;
using timeline::TrackKind;

namespace {

ClipId addShape(Project& project, Micros start, Micros duration) { return edit::addClip(project, timeline::ShapeContent{}, start, duration); }
ClipId addText(Project& project, const std::string& text, Micros start, Micros duration) { return edit::addClip(project, timeline::TextContent{.text = text}, start, duration); }
ClipId addMain(Project& project, Micros duration) { return edit::insertContentIntoMain(project, timeline::BackdropContent{"plain", {}, {}}, project.main().clips.empty() ? 0 : project.main().clips.back().end(), duration); }

const GroupContent& groupOf(const Project& project, ClipId id) { return *project.clip(id)->as<GroupContent>(); }

ClipId group(Project& project, const std::vector<ClipId>& clips) {
    ClipId made = ClipId::None;
    CHECK(edit::makeGroup(project, clips, "Group 1", &made).ok());
    return made;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

}  // namespace

TEST(clips_become_a_group_and_come_out_where_they_were) {
    Project project;
    addMain(project, 10 * kSecond);
    const ClipId shape = addShape(project, 2 * kSecond, 3 * kSecond), text = addText(project, "hello", 3 * kSecond, 4 * kSecond);
    const Project before = project;
    const ClipId id = group(project, {shape, text});
    const Clip& made = *project.clip(id);
    CHECK_EQ(2 * kSecond, made.start);
    CHECK_EQ(5 * kSecond, made.duration);
    CHECK(project.trackOf(id)->kind == TrackKind::Text);  // in the place of the topmost
    CHECK(project.clip(shape) == nullptr && project.clip(text) == nullptr);
    CHECK_EQ(kSecond, groupOf(project, id).tracks.back().clips.front().start);
    CHECK_EQ(before.duration(), project.duration());

    CHECK(edit::ungroup(project, id).ok());
    CHECK(project.clip(id) == nullptr);
    CHECK(*project.clip(shape) == *before.clip(shape));
    CHECK(*project.clip(text) == *before.clip(text));
    CHECK(project.trackOf(text)->kind == TrackKind::Text && project.trackOf(shape)->kind == TrackKind::Overlay);
}

TEST(main_clips_that_follow_each_other_become_a_group_in_their_place) {
    Project project;
    const ClipId a = addMain(project, 2 * kSecond), b = addMain(project, 3 * kSecond), c = addMain(project, 4 * kSecond);
    CHECK(!edit::makeGroup(project, {a, c}, "no").ok());
    project.clip(a)->transition.id = "fade";
    project.clip(b)->transition.id = "wipe";
    const ClipId id = group(project, {a, b});
    CHECK_EQ(size_t{2}, project.main().clips.size());
    CHECK(project.main().clips.front().id == id && project.main().clips.front().duration == 5 * kSecond);
    CHECK_EQ(std::string("wipe"), project.clip(id)->transition.id);
    CHECK_EQ(std::string("fade"), groupOf(project, id).tracks.front().clips.front().transition.id);
    CHECK(edit::ungroup(project, id).ok());
    CHECK_EQ(size_t{3}, project.main().clips.size());
    CHECK(project.main().clips[1].id == b && project.main().clips[1].transition.id == "wipe" && project.main().clips[2].id == c);
}

TEST(what_is_done_to_a_group_goes_on_with_its_clips) {
    Project project;
    addMain(project, 5 * kSecond);
    const ClipId shape = addShape(project, 0, 2 * kSecond);
    project.clip(shape)->look.transform.x = 0.2f;
    const ClipId id = group(project, {shape});
    timeline::Transform& transform = project.clip(id)->look.transform;
    transform.scale = 2.0f;
    transform.rotation = 90.0f;
    transform.y = 0.1f;
    CHECK(edit::ungroup(project, id).ok());
    const timeline::Transform& own = project.clip(shape)->look.transform;
    CHECK(near(0, own.x.base()) && near(0.5f, own.y.base()) && near(2, own.scale.base()) && near(90, own.rotation.base()));
}

TEST(a_group_is_edited_from_inside_and_stays_seen_whole) {
    Project project;
    addMain(project, 20 * kSecond);
    const ClipId shape = addShape(project, 4 * kSecond, 2 * kSecond);
    const ClipId inner = group(project, {shape}), outer = group(project, {inner});
    project.markers = {kSecond, 5 * kSecond};
    const edit::GroupPath path{outer, inner};
    Project inside = *edit::openGroup(project, path);
    CHECK_EQ(2 * kSecond, inside.duration());
    CHECK(inside.markers == std::vector<Micros>{kSecond});
    const ClipId text = addText(inside, "longer", kSecond, 5 * kSecond);
    inside.markers.push_back(2 * kSecond);
    edit::closeGroup(project, path, inside);
    CHECK_EQ(6 * kSecond, project.clip(outer)->duration);
    CHECK_EQ(6 * kSecond, edit::openGroup(project, {outer})->clip(inner)->duration);
    CHECK(edit::openGroup(project, path)->clip(text) != nullptr);
    CHECK(project.markers == (std::vector<Micros>{kSecond, 5 * kSecond, 6 * kSecond}));
    CHECK(project.newId<ClipId>() > text);
    CHECK(!edit::openGroup(project, {inner}));
}

TEST(a_group_is_cut_copied_and_trimmed_like_a_video) {
    Project project;
    addMain(project, 20 * kSecond);
    const ClipId id = group(project, {addShape(project, 0, 4 * kSecond), addText(project, "x", 0, 4 * kSecond)});
    ClipId right = ClipId::None;
    CHECK(edit::split(project, id, 3 * kSecond, &right).ok());
    CHECK_EQ(3 * kSecond, groupOf(project, right).start);
    std::set<ClipId> ids;
    size_t count = 0;
    timeline::forEachClip(project.tracks, [&](const Clip& clip) {
        ids.insert(clip.id);
        count++;
    });
    CHECK_EQ(size_t{7}, count);
    CHECK_EQ(count, ids.size());
    edit::remove(project, right);
    edit::trimEnd(project, id, 9 * kSecond);
    CHECK_EQ(4 * kSecond, project.clip(id)->duration);  // there is no more in it
}

TEST(in_a_copy_of_a_group_layers_are_pinned_to_the_copy_of_their_video) {
    Project project;
    timeline::Asset file = samples::video();
    file.targets.push_back({.id = timeline::TargetId{77}});
    const ClipId video = edit::insertIntoMain(project, edit::addAsset(project, file), 0), text = addText(project, "me", 0, 4 * kSecond);
    project.clip(text)->pin.target = timeline::TargetId{77};
    project.clip(text)->pin.clip = video;
    const ClipId id = group(project, {video, text});
    ClipId right = ClipId::None;
    CHECK(edit::split(project, id, 2 * kSecond, &right).ok());
    const GroupContent& copy = groupOf(project, right);
    CHECK(copy.tracks.back().clips.front().pin.clip == copy.tracks.front().clips.front().id);
    CHECK(groupOf(project, id).tracks.back().clips.front().pin.clip == video);
}

TEST(a_group_is_kept_in_the_file) {
    Project project;
    addMain(project, 5 * kSecond);
    const ClipId inner = group(project, {addShape(project, kSecond, kSecond)});
    const ClipId outer = group(project, {inner, addText(project, "x", 0, kSecond)});
    edit::renameGroup(project, outer, "Intro");
    Project read;
    CHECK(storage::fromJson(storage::toJson(project), read).ok());
    CHECK(read == project);
    CHECK_EQ(std::string("Group 1"), edit::nextGroupName(Project{}));
}

TEST(a_group_is_planned_with_its_layers_at_their_time) {
    Project project;
    addMain(project, 9 * kSecond);
    const ClipId text = addText(project, "x", 2 * kSecond, 2 * kSecond), shape = addShape(project, 3 * kSecond, 3 * kSecond);
    const ClipId id = group(project, {text, shape});
    project.clip(id)->look.transform.scale = 0.5f;
    const auto inside = [&](Micros time) {
        const render::FramePlan plan = render::planFrame(project, time);
        return std::get<render::GroupSource>(std::get<render::DrawLayer>(plan.steps.back()).layer.source).plan->steps.size();
    };
    CHECK_EQ(size_t{1}, inside(2 * kSecond));
    CHECK_EQ(size_t{2}, inside(3 * kSecond + 1));
    CHECK_EQ(size_t{1}, inside(5 * kSecond));
}

TEST(a_session_goes_into_a_group_and_out_again) {
    fakes::Device device;
    studio::Tools tools = device.tools();
    Project project;
    addMain(project, 10 * kSecond);
    const ClipId shape = addShape(project, 4 * kSecond, 2 * kSecond);
    const ClipId id = group(project, {shape});
    studio::Session session(tools, "group", project);
    session.seek(5 * kSecond);
    session.enterGroup(id);
    CHECK(session.inGroup() && session.playhead() == kSecond && session.wholeTime(kSecond) == 5 * kSecond);
    session.select(shape);
    session.tweak("x", [](Clip& clip, Micros) { clip.look.transform.x = 0.3f; });
    session.release();
    CHECK(near(0.3f, session.selected()->look.transform.x.base()));
    session.undo();
    CHECK(session.inGroup() && near(0, session.project().clip(shape)->look.transform.x.base()));
    session.redo();
    session.leaveGroup();
    CHECK(session.playhead() == 5 * kSecond && session.selection() == id);
    CHECK(near(0.3f, groupOf(session.project(), id).tracks.back().clips.front().look.transform.x.base()));

    session.enterGroup(id);
    session.change([shape](Project& inside) { edit::remove(inside, shape); });
    session.leaveGroup();
    CHECK(session.project().clip(id) == nullptr);  // nothing was left in it
}

TEST(loose_layers_of_a_group_have_room_beyond_the_canvas) {
    Project project;
    addMain(project, 5 * kSecond);
    const ClipId shape = addShape(project, 0, 2 * kSecond);
    const auto withRoom = [&] {
        Project inside;
        inside.tracks.push_back(project.tracks.back());
        return render::planWithRoom(render::planFrame(inside, 0), 9.0f / 16, 2);
    };
    CHECK(!withRoom());
    project.clip(shape)->look.transform.x = 0.25f;
    const auto plan = withRoom();
    CHECK(plan && near(0.125f, std::get<render::DrawLayer>(plan->steps.front()).layer.x));
    project.clip(shape)->look.transform.x = 0.25f;
    CHECK(!render::planWithRoom(render::planFrame(project, 0), 9.0f / 16, 2));  // a scene has a frame
}

