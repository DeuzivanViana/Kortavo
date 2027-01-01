#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>

#include "base/files.h"
#include "base/font_file.h"
#include "base/tar.h"
#include "captions/caption_track.h"
#include "check.h"
#include "edit/pins.h"
#include "edit/groups.h"
#include "fakes.h"
#include "samples.h"
#include "storage/preferences.h"
#include "storage/project_copy.h"
#include "storage/project_digest.h"
#include "storage/project_json.h"
#include "storage/project_package.h"
#include "storage/project_store.h"
#include "storage/shelf.h"

using namespace kortavo;
using namespace kortavo::storage;

namespace {

// One of everything.
timeline::Project fullProject() {
    samples::ThreeClips s;
    timeline::Project project = s.project;
    project.name = "Férias \"2026\"";
    project.canvas = {16, 9, {1, 2, 3}, 0.4f};
    project.canvas.asFirst = true;
    project.markers = {kSecond, 3 * kSecond};
    edit::setTransition(project, s.a, "dissolve", kSecond);
    edit::setSpeed(project, s.b, 1.3);
    timeline::Look& look = project.clip(s.b)->look;
    look.transform.x.addKey({0, 0.1f, timeline::easingNamed("hold")});
    look.transform.x.addKey({kSecond, 0.7f});
    project.clip(s.b)->as<timeline::MediaContent>()->steady = 0.4f;
    project.assets.front().motion.path = std::make_shared<const timeline::MotionPath>(timeline::MotionPath{.from = kSecond, .points = {{}, {0.125f, -0.25f, 0.5f}}});
    look.mask.shape = timeline::MaskShape::Free;
    look.mask.path = {{.nodes = std::vector<timeline::Node>(3)}};
    look.mask.path[0].nodes[1].x.addKey({0, 0.25f});
    look.mask.path[0].nodes[1].x.addKey({kSecond, 0.5f});
    look.motion.blur = 0.6f;
    look.chroma.on = true;
    look.chroma.more = {{1, 2, 3}, {4, 5, 6}};
    look.chroma.method = timeline::KeyMethod::Exact;
    look.chroma.shrink = -0.25f;
    look.chroma.reach.addKey({0, 0.2f});
    look.chroma.reach.addKey({kSecond, 0.6f});
    look.blend = timeline::Blend::Screen;
    look.filter = {"noir", 0.4f};
    timeline::EffectUse glow;
    glow.id = "glow";
    glow.dials[0] = 0.25f;
    glow.dials[1].addKey({0, 0.1f, timeline::easingNamed("bounce")});
    glow.dials[1].addKey({kSecond, 0.9f});
    glow.color = {5, 6, 7};
    glow.from = kSecond;
    glow.to = 2 * kSecond;
    glow.timing = {.by = timeline::Rhythm::Points, .rate = 3, .every = 4, .lasts = 0.5f, .shift = -0.25f, .points = {kSecond, 2 * kSecond}};
    timeline::EffectUse off = glow;
    off.id = "mirror";
    off.on = false;
    look.effects = {glow, off};
    edit::addMedia(project, edit::addAsset(project, samples::music()), kSecond);
    timeline::ShapeContent star;
    star.outline = "star";
    star.color = {9, 8, 7, 6};
    star.dials[0].addKey({0, 5, timeline::easingNamed("bounce")});
    star.dials[0].setBend(0, {timeline::Bend::Turn::Free, 0.5f, -0.25f});
    star.dials[1].addKey({0, 1, timeline::easingNamed("glide"), {timeline::Bend::Turn::Round}});
    star.drawn = {{0.5f, -0.25f}};
    edit::addClip(project, star, 0, kSecond);
    timeline::ShapeContent own;
    own.outline = "path";
    timeline::Node corner, curved;
    corner.x = 0.5f;
    corner.round = 0.25f;
    curved.y = -0.5f;
    curved.inX = -0.25f;
    curved.outX.addKey({0, 0.25f});
    curved.outX.addKey({kSecond, 0.75f});
    curved.smooth = true;
    own.path = {{{corner, curved, corner}, true}, {{curved, corner}, false}};
    edit::addClip(project, own, 0, kSecond);
    edit::addClip(project, timeline::EffectContent{}, 0, kSecond);
    timeline::BackdropContent backdrop{"mesh", {1, 1, 1}, {2, 2, 2}, {3, 3, 3}};
    backdrop.dials[1] = 4;
    backdrop.zoom.addKey({kSecond / 2, 2, {}});
    backdrop.line = 0.01f;
    backdrop.glow = 0.5f;
    backdrop.warp = "flow";
    backdrop.bend = 0.25f;
    backdrop.speed = 1.5f;
    backdrop.start = -kSecond;
    edit::insertContentIntoMain(project, backdrop, 0, kSecond);
    timeline::TargetPath path{kSecond, kSecond / 30, {{0.25f, -0.5f, 1, 0, true}, {0.5f, 0.125f, 1.5f, -90, false}}};
    const auto target = edit::addTarget(project, project.assets.front().id, 0.25f, 0.5f, path);
    project.clip(s.b)->pin = {target, s.a, {0.5f, 0.25f, 2, 45}, false, true, true, true, 0.5f};
    project.clip(s.b)->locked = true;
    project.clip(s.c)->as<timeline::MediaContent>()->curve = {{kSecond, 0.5}, {2 * kSecond, 3}};
    project.clip(s.c)->as<timeline::MediaContent>()->smooth = true;
    project.tracks.back().locked = true;
    project.tracks.back().clips.front().follow = timeline::Follow::Always;
    captions::addToProject(project, {{0, kSecond, "olá mundo", {{"olá", 0, 500'000}, {"mundo", 500'000, kSecond}}}}, true);
    return project;
}

using fakes::TempFolder;

}  // namespace

TEST(a_saved_project_comes_back_the_same) {
    const timeline::Project project = fullProject();
    timeline::Project read;
    CHECK(fromJson(toJson(project), read).ok());
    CHECK(read == project);
}

TEST(the_look_of_a_text_is_saved) {
    timeline::Project project;
    timeline::TextContent text{"abc", {}, {}, {}};
    text.style.font = "anton";
    text.style.glow = 0.3f;
    text.style.glowColor = {1, 2, 3};
    text.style.second = {4, 5, 6};
    text.style.shadowColor = {7, 8, 9, 100};
    timeline::Clip clip;
    clip.id = project.newId<timeline::ClipId>();
    clip.duration = kSecond;
    clip.content = text;
    project.tracks.push_back({.id = project.newId<timeline::TrackId>(), .kind = timeline::TrackKind::Text, .clips = {clip}});
    timeline::Project loaded;
    CHECK(storage::fromJson(storage::toJson(project), loaded).ok());
    CHECK(loaded == project);
}

TEST(damaged_files_are_refused) {
    timeline::Project project;
    CHECK(!fromJson("", project).ok());
    CHECK(!fromJson("[1, 2]", project).ok());
    CHECK(!fromJson(toJson(fullProject()).substr(0, 900), project).ok());
}

TEST(what_makes_no_sense_is_repaired) {
    timeline::Project project;
    CHECK(fromJson(R"({"tracks": [
        {"id": 5, "kind": 3, "clips": [
            {"id": 7, "start": 5, "duration": 1000000, "content": {"kind": "text", "text": "a"}},
            {"id": 7, "start": 6, "duration": 1000000, "content": {"kind": "text", "text": "b"}},
            {"id": 8, "start": -5, "duration": 10, "content": {"kind": "text"}},
            {"id": 9, "start": 0, "duration": 10, "content": {"kind": "media", "asset": 77}}]},
        {"id": 5, "kind": 99, "clips": "none"}], "nextId": 1, "canvas": {"ratioWidth": 0}})", project).ok());
    CHECK(project.main().kind == timeline::TrackKind::Main);
    const timeline::Track& text = project.tracks.back();
    CHECK_EQ(size_t{2}, text.clips.size());
    CHECK(text.clips[0].id != text.clips[1].id);
    CHECK(text.clips[1].start >= text.clips[0].end());
    CHECK(project.canvas.ratioWidth > 0);
    CHECK(project.nextId > 9);
}

TEST(a_project_has_one_main_track_and_files_of_a_size_that_can_be) {
    timeline::Project project;
    CHECK(fromJson(R"({"assets": [{"id": 1, "width": 2147483647, "height": -5, "duration": 9e18}], "tracks": [
        {"id": 2, "kind": 0, "clips": [{"id": 3, "duration": 1000000, "content": {"kind": "shape"}}]},
        {"id": 4, "kind": 0, "clips": [{"id": 5, "duration": 1000000, "content": {"kind": "shape"}}]}]})", project).ok());
    CHECK(project.tracks[0].kind == timeline::TrackKind::Main && project.tracks[1].kind == timeline::TrackKind::Overlay);
    CHECK(project.assets[0].width <= 1 << 16 && project.assets[0].height == 0 && project.assets[0].duration <= 24 * 3600 * kSecond);
    // It was looked for on the first track, and written over its end.
    CHECK(edit::makeGroup(project, {timeline::ClipId{5}}, "Group 1", nullptr).ok());
}

TEST(projects_live_in_folders_that_can_move) {
    TempFolder temp;
    ProjectStore store((temp.path / "a").string());
    std::string id;
    timeline::Project trip;
    trip.name = "Trip";
    CHECK(store.create(trip, id).ok());
    timeline::Project project;
    CHECK(store.load(id, project).ok());
    edit::insertIntoMain(project, edit::addAsset(project, samples::video(store.mediaFolder(id) + "/v.mp4")), 0);
    CHECK(store.save(id, project).ok());
    CHECK(store.duplicate(id).ok());
    CHECK_EQ(size_t{2}, store.list().size());

    std::filesystem::rename(temp.path / "a", temp.path / "b");
    ProjectStore moved((temp.path / "b").string());
    CHECK(moved.load(id, project).ok());
    CHECK_EQ(moved.mediaFolder(id) + "/v.mp4", project.assets[0].path);
    CHECK(moved.remove(id).ok());
    CHECK_EQ(size_t{1}, moved.list().size());
    CHECK_EQ(std::string("Trip copy"), moved.list()[0].name);
}

TEST(projects_of_the_first_version_still_open) {
    timeline::Project project;
    CHECK(fromJson(R"({"version": 1, "tracks": [{"id": 1, "kind": 0, "clips": []}, {"id": 2, "kind": 1, "clips": [
        {"id": 3, "start": 0, "duration": 2000000, "content": {"kind": "shape", "shape": "star", "color": "#FF0000FF"},
         "look": {"transform": {"x": {"keys": [[0, 0.1, 0], [1000000, 0.5, 0]]}}}}]}], "nextId": 4})", project).ok());
    const timeline::Clip* clip = project.clip(timeline::ClipId{3});
    CHECK(clip != nullptr && clip->as<timeline::ShapeContent>() != nullptr);
}

TEST(a_project_of_a_newer_version_is_refused_and_keeps_its_files) {
    TempFolder temp;
    ProjectStore store((temp.path / "a").string());
    std::string id;
    CHECK(store.create({}, id).ok());
    const std::string file = files::join(store.mediaFolder(id), "dance.mp4"), json = (temp.path / "a" / id / "project.json").string();
    CHECK(files::write(file, "a video").ok());
    // What a later version may add: a kind of clip this one has never heard of.
    CHECK(files::write(json, R"({"version": 1000, "name": "Later", "assets": [{"id": 9, "path": "media/dance.mp4"}], "tracks": [{"id": 1, "kind": 0, "clips": [
        {"id": 2, "start": 0, "duration": 2000000, "content": {"kind": "hologram", "asset": 9}}]}], "nextId": 10})").ok());

    timeline::Project project;
    const Status status = store.load(id, project);
    CHECK(!status.ok());
    CHECK(status.message().find("newer") != std::string::npos);
    CHECK(files::exists(file));
}

TEST(a_project_that_cannot_be_opened_is_in_the_list_with_the_reason) {
    TempFolder temp;
    ProjectStore store((temp.path / "a").string());
    std::string good, bad, later;
    timeline::Project trip;
    trip.name = "Trip";
    CHECK(store.create(trip, good).ok() && store.create(trip, bad).ok() && store.create(trip, later).ok());
    CHECK(files::write((temp.path / "a" / bad / "project.json").string(), "{ cut in the mid").ok());
    CHECK(files::write((temp.path / "a" / later / "project.json").string(), R"({"version": 1000, "name": "Later", "tracks": []})").ok());
    (void)store.exportFolder();  // is no project

    const std::vector<ProjectSummary> all = store.list();
    CHECK_EQ(size_t{3}, all.size());
    for (const ProjectSummary& summary : all) {
        CHECK_EQ(summary.id != good, !summary.problem.empty());
        if (summary.id == later) CHECK_EQ(std::string("Later"), summary.name);
        CHECK(!summary.name.empty());
    }
    CHECK(store.remove(bad).ok());
    CHECK_EQ(size_t{2}, store.list().size());
}

TEST(the_list_reads_a_project_only_once_as_long_as_it_stays) {
    TempFolder temp;
    ProjectStore store((temp.path / "a").string());
    timeline::Project trip;
    trip.name = "Trip";
    edit::insertIntoMain(trip, edit::addAsset(trip, samples::video()), 0);
    std::string id;
    CHECK(store.create(trip, id).ok());
    const std::filesystem::path file = temp.path / "a" / id / "project.json";
    // As long and as old as it was, but nothing anybody could read.
    const auto hide = [&file] {
        const auto changed = std::filesystem::last_write_time(file);
        CHECK(files::write(file.string(), std::string(std::filesystem::file_size(file), 'x')).ok());
        std::filesystem::last_write_time(file, changed);
    };
    hide();
    CHECK_EQ(size_t{1}, store.list().size());
    CHECK_EQ(std::string("Trip"), store.list().front().name);
    CHECK_EQ(10 * kSecond, store.list().front().duration);

    // One that came another way, as from an earlier version, is read and then known too.
    trip.name = "Journey";
    CHECK(files::write(file.string(), toJson(trip)).ok());
    CHECK_EQ(std::string("Journey"), store.list().front().name);
    hide();
    CHECK_EQ(std::string("Journey"), store.list().front().name);

    // And never believed about another one.
    CHECK(files::write(file.string(), "{}").ok());
    CHECK(!store.list().front().problem.empty());
}

TEST(what_was_read_while_a_project_was_written_is_not_believed) {
    TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string file = (temp.path / "project.json").string(), digest = (temp.path / "summary.json").string();
    CHECK(files::write(file, "before").ok());
    const std::string stamp = stampOf(file);
    writeDigest(digest, stamp, {"Before", kSecond});
    CHECK(readDigest(digest, stampOf(file))->name == "Before");
    CHECK(files::write(file, "after that").ok());
    writeDigest(digest, stamp, {"Before", kSecond});  // whoever read the old one comes late
    CHECK(!readDigest(digest, stampOf(file)));
    CHECK(stampOf("nowhere").empty() && !readDigest(digest, ""));
}

TEST(a_crop_always_leaves_something_of_the_picture) {
    timeline::Project project;
    const timeline::AssetId file = edit::addAsset(project, samples::video("a.mp4", kSecond));
    const timeline::ClipId id = edit::insertIntoMain(project, file, 0);
    for (const timeline::Crop& crop : {timeline::Crop{0.5f, 1, 0.5f, 0}, timeline::Crop{1, 0.2f, 0, 0.8f}, timeline::Crop{-1, 7, 1e30f, -2}}) {
        project.clip(id)->look.crop = crop;
        timeline::Project read;
        CHECK(fromJson(toJson(project), read).ok());
        const timeline::Crop kept = read.main().clips.front().look.crop;
        for (const float side : {kept.left, kept.top, kept.right, kept.bottom}) CHECK(side >= 0);
        CHECK(kept.left + kept.right < 1 && kept.top + kept.bottom < 1);
    }
    project.clip(id)->look.crop = {0.1f, 0.2f, 0.3f, 0.4f};
    timeline::Project read;
    CHECK(fromJson(toJson(project), read).ok());
    CHECK((read.main().clips.front().look.crop == timeline::Crop{0.1f, 0.2f, 0.3f, 0.4f}));
}

TEST(preferences_stay_and_damaged_ones_do_not_matter) {
    TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string path = (temp.path / "preferences.json").string();
    PreferencesFile(path).change([](Preferences& p) {
        p.theme = "light";
        p.thirds = true;
        p.speechLanguage = "pt";
    });
    const Preferences read = PreferencesFile(path).get();
    CHECK(read.theme == "light" && read.thirds);
    CHECK_EQ(std::string("pt"), read.speechLanguage);
    CHECK(files::write(path, "{\"look\": 77").ok());
    CHECK(PreferencesFile(path).get() == Preferences{});
    CHECK(files::write(path, R"({"look": 77, "ratioWidth": -4, "framesPerSecond": 0, "silenceShortest": -3, "silenceAir": 9})").ok());
    const Preferences repaired = PreferencesFile(path).get();
    CHECK(repaired.ratioWidth > 0 && repaired.framesPerSecond > 0);
    CHECK(repaired.silenceShortest > 0 && repaired.silenceAir < 1);
    CHECK(repaired.theme.empty());
    // Everybody begins anew with the careful ones, also who had saved the others before.
    CHECK(files::write(path, R"({"preview": 0, "sixtyFrames": false, "thirds": true})").ok());
    PreferencesFile saver(path);
    CHECK(saver.get().preview == Preferences::Preview::Smooth && saver.get().sixtyFrames && saver.get().thirds);
    saver.change([](Preferences& p) { p.sixtyFrames = false; });
    CHECK(!PreferencesFile(path).get().sixtyFrames);
}

TEST(what_can_be_made_again_can_be_cleared) {
    TempFolder temp;
    ProjectStore store(temp.path.string());
    std::string id;
    CHECK(store.create({}, id).ok());
    std::filesystem::create_directories(store.previewFolder(id));
    CHECK(files::write(files::join(store.mediaFolder(id), "a.mp4"), std::string(1000, 'x')).ok());
    CHECK(files::write(files::join(store.previewFolder(id), "a.mp4.png"), std::string(300, 'x')).ok());
    CHECK(files::write(files::join(store.exportFolder(), "movie.mp4"), std::string(50, 'x')).ok());
    const ProjectSize size = store.sizeOf(id);
    CHECK_EQ(int64_t{1000}, size.media);
    CHECK_EQ(int64_t{300}, size.previews);
    CHECK(size.rest > 0);  // the project itself
    CHECK_EQ(int64_t{50}, store.sizeOfExports());
    CHECK(store.clearPreviews(id).ok() && store.clearExports().ok());
    CHECK(store.sizeOf(id).previews == 0 && store.sizeOf(id).media == 1000 && store.sizeOfExports() == 0);
    CHECK_EQ(int64_t{0}, store.sizeOf("nobody").total());
}

TEST(favorites_and_what_was_used_last_are_kept) {
    TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string path = (temp.path / "shelf.json").string();
    {
        storage::Shelf shelf(path);
        CHECK(shelf.toggleFavorite("filter", "drama") && shelf.toggleFavorite("filter", "noir"));
        CHECK(!shelf.toggleFavorite("filter", "drama"));
        for (int i = 0; i < 20; i++) shelf.use("filter", "f" + std::to_string(i));
        shelf.use("filter", "f15");
        shelf.use("filter", "");  // none is nothing to come back to
    }
    const storage::Shelf shelf(path);
    CHECK(shelf.favorites("filter") == std::vector<std::string>{"noir"});
    CHECK(shelf.isFavorite("filter", "noir") && !shelf.isFavorite("font", "noir"));
    const std::vector<std::string> recent = shelf.recent("filter");
    CHECK_EQ(storage::Shelf::kMostRecent, recent.size());
    CHECK(recent[0] == "f15" && recent[1] == "f19" && std::count(recent.begin(), recent.end(), "f15") == 1);
    CHECK(files::write(path, R"({"filter": {"favorites": [1, "a", "a", ""], "recent": 7}, "font": 3})").ok());
    CHECK(storage::Shelf(path).favorites("filter") == std::vector<std::string>{"a"} && storage::Shelf(path).recent("filter").empty());
    CHECK(files::write(path, "{\"filter").ok());
    CHECK(storage::Shelf(path).favorites("filter").empty());
}

TEST(backgrounds_the_user_saves_stay) {
    TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string path = (temp.path / "backgrounds.json").string();
    timeline::BackdropContent rings;
    rings.pattern = "rings";
    rings.warp = "swirl";
    rings.dials = {21, 3, 0.5f};
    rings.zoom.addKey({0, 1});
    rings.zoom.addKey({kSecond, 2});
    BackdropStyles styles(path);
    CHECK(styles.all().empty());
    CHECK(styles.add("Mine", rings).ok());
    CHECK_EQ(std::string("Mine 2"), styles.freeName("Mine"));
    CHECK(styles.add("Other", {}).ok());
    CHECK_EQ(std::string("Other"), styles.all().front().name);
    const int mine = styles.all().back().id;
    CHECK(styles.rename(mine, "Best").ok());

    const BackdropStyles read(path);
    CHECK_EQ(size_t{2}, read.all().size());
    CHECK(read.find(mine) != nullptr && read.find(mine)->name == "Best" && read.find(mine)->content == rings);

    // Another look is another number: pictures of the old one are of no use. A number never comes back.
    CHECK(styles.replace(mine, {}).ok());
    CHECK(styles.find(mine) == nullptr && styles.all().back().name == "Best");
    const int latest = styles.all().back().id;
    CHECK(styles.remove(latest).ok());
    BackdropStyles again(path);
    CHECK(again.add("New", rings).ok());
    CHECK(again.all().front().id > latest);

    CHECK(files::write(path, "{\"styles\": 7").ok());
    CHECK(BackdropStyles(path).all().empty());
    CHECK(files::write(path, R"({"lastId": -5, "styles": [{"id": 3, "name": "a", "content": {"speed": 1e30}}, {"id": 3}, {"id": -1}, 8]})").ok());
    const BackdropStyles repaired(path);
    CHECK_EQ(size_t{1}, repaired.all().size());
    CHECK(repaired.all().front().content.speed <= timeline::kFastestBackdrop);
}

TEST(a_strange_rhythm_is_made_a_possible_one) {
    timeline::Project project;
    CHECK(fromJson(R"({"version": 1, "tracks": [{"id": 1, "kind": 0, "clips": []}, {"id": 2, "kind": 1, "clips": [{"id": 3, "start": 0, "duration": 2000000, "content": {"kind": "shape", "shape": "star"}, "look": {"effects": [
        {"id": "glitch", "timing": {"by": 99, "rate": -5, "every": 0, "lasts": 1e30, "shift": 700, "points": [5000000, -9000000000, 1000000, 1000000]}}]}}]}], "nextId": 4})", project).ok());
    const timeline::Clip* clip = project.clip(timeline::ClipId{3});
    CHECK(clip != nullptr && clip->look.effects.size() == 1);
    if (clip == nullptr) return;
    const timeline::Timing& timing = clip->look.effects[0].timing;
    CHECK(timing.by == timeline::Rhythm::Always && timing.rate == timeline::kSlowestRate && timing.every == 1);
    CHECK(timing.lasts == timeline::kLongestHit && timing.shift == timeline::kMostShift);
    CHECK((timing.points == std::vector<Micros>{kSecond, 5 * kSecond}));
}

TEST(the_one_effect_of_older_projects_begins_the_stack) {
    timeline::Project project;
    CHECK(fromJson(R"({"version": 1, "tracks": [{"id": 1, "kind": 0, "clips": []}, {"id": 2, "kind": 1, "clips": [
        {"id": 3, "start": 0, "duration": 2000000, "content": {"kind": "shape", "shape": "star"}, "look": {"effect": {"id": "glitch", "amount": 0.25}}}]}], "nextId": 4})", project).ok());
    const auto& effects = project.clip(timeline::ClipId{3})->look.effects;
    CHECK(effects.size() == 1 && effects[0].id == "glitch" && effects[0].on && effects[0].amount.at(0) == 0.25f);
}

TEST(a_project_only_reaches_the_files_in_its_folder) {
    TempFolder temp;
    ProjectStore store(temp.path.string());
    std::string id;
    CHECK(store.create({}, id).ok());
    CHECK(files::write(files::join(files::join(temp.path.string(), id), "project.json"), R"({"tracks": [], "assets": [
        {"id": 1, "path": "/data/secret.mp4"}, {"id": 2, "path": "../../preferences.json"}, {"id": 3, "path": "media/../../other/media/v.mp4"}, {"id": 4, "path": "media/v.mp4"}]})").ok());
    timeline::Project project;
    CHECK(store.load(id, project).ok());
    const std::string media = store.mediaFolder(id) + '/';
    CHECK_EQ(size_t{4}, project.assets.size());
    CHECK_EQ(media + "secret.mp4", project.assets[0].path);
    CHECK_EQ(media + "preferences.json", project.assets[1].path);
    CHECK_EQ(media + "v.mp4", project.assets[2].path);
    CHECK_EQ(media + "v.mp4", project.assets[3].path);
}

TEST(fields_of_the_wrong_kind_never_stop_the_program) {
    timeline::Project project;
    CHECK(fromJson(R"({"tracks": [], "nextId": 4294967295, "markers": [1e300, "x", null], "assets": [
        {"id": 1, "duration": 1e300, "width": 99999999999999, "motion": {"from": "x", "step": [], "points": [1, 2, 3]}},
        {"id": 4294967295, "path": 7, "motion": {"points": [1e300, 2, 3]}}]})", project).ok());
    CHECK(project.nextId > 1 && project.nextId < 0xFFFFFFFFu);
    CHECK(project.assets.size() == 2 && project.assets[0].duration >= 0 && project.assets[0].width > 0);
    CHECK(project.assets[0].motion && project.assets[0].motion->step > 0);
}

TEST(the_look_chosen_before_there_were_themes_stays) {
    TempFolder temp;
    std::filesystem::create_directories(temp.path);
    const std::string path = (temp.path / "preferences.json").string();
    CHECK(files::write(path, R"({"look": 2})").ok());
    CHECK_EQ(std::string("light"), PreferencesFile(path).get().theme);
    CHECK(files::write(path, R"({"look": 0, "theme": "violet"})").ok());
    CHECK_EQ(std::string("violet"), PreferencesFile(path).get().theme);
}

namespace {

// A project with a video that is used, one that is not, and a cover.
std::string makeTrip(ProjectStore& store) {
    timeline::Project project;
    project.name = "Trip";
    std::string id;
    CHECK(store.create(project, id).ok());
    const std::string used = store.mediaFolder(id) + "/a very long name \xC3\xA9 of a beach.mp4", unused = store.mediaFolder(id) + "/unused.mp4";
    CHECK(files::write(used, std::string(3000, 'v')).ok());
    CHECK(files::write(unused, "unused").ok());
    CHECK(files::write(store.coverPath(id), "cover").ok());
    edit::insertIntoMain(project, edit::addAsset(project, samples::video(used)), 0);
    edit::addAsset(project, samples::video(unused));
    project.markers = {1000, 2000};
    CHECK(store.save(id, project).ok());
    return id;
}

}  // namespace

TEST(a_project_travels_in_one_file) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    storage::UserFonts fonts((temp.path / "fonts").string());
    const std::string id = makeTrip(here), package = (temp.path / "trip.kortavo").string();
    Progress progress;
    CHECK(storage::packProject(here, fonts, id, package, progress).ok());

    std::string arrived;
    CHECK(storage::unpackProject(there, fonts, package, progress, arrived).ok());
    timeline::Project before, after;
    CHECK(here.load(id, before).ok());
    CHECK(there.load(arrived, after).ok());
    CHECK_EQ(before.name, after.name);
    CHECK_EQ(before.duration(), after.duration());
    CHECK(before.markers == after.markers);
    CHECK_EQ(size_t{1}, after.assets.size());
    CHECK_EQ(std::string(3000, 'v'), files::read(after.assets[0].path).value_or(""));
    CHECK_EQ(std::string("cover"), files::read(there.coverPath(arrived)).value_or(""));
    // The same file twice makes two projects.
    CHECK(storage::unpackProject(there, fonts, package, progress, arrived).ok());
    CHECK_EQ(size_t{2}, there.list().size());
}

TEST(fonts_of_the_user_are_known_by_what_is_in_them) {
    TempFolder temp;
    const std::string folder = (temp.path / "fonts").string(), file = files::read(KORTAVO_SOURCES "/../fonts/Lobster.ttf").value_or("");
    std::string id, again;
    {
        storage::UserFonts fonts(folder);
        CHECK(fonts.add(file, "x.ttf", id).ok() && fonts.add(file, "y.ttf", again).ok());
        CHECK_EQ(id, again);
        CHECK(storage::isUserFont(id));
        for (const std::string& bad : {std::string("text"), std::string("wOF2 and so on"), file.substr(0, 200), file.substr(0, file.size() / 2)}) CHECK(!fonts.add(bad, "x.ttf", again).ok());
    }
    storage::UserFonts fonts(folder);
    CHECK_EQ(size_t{1}, fonts.all().size());
    CHECK_EQ(std::string("Lobster"), fonts.all().front().name);
    CHECK_EQ(file, files::read(fonts.pathOf(id)).value_or(""));
    for (const std::string& strange : {"user-../../../etc/pass", "user-", "sans", "fonts.json"}) CHECK(fonts.pathOf(strange).empty());
    CHECK(fonts.remove(id).ok());
    CHECK(fonts.all().empty() && fonts.pathOf(id).empty());
}

TEST(every_font_of_the_program_tells_its_name) {
    int count = 0;
    for (const std::string& path : files::entriesOf(KORTAVO_SOURCES "/../fonts")) {
        if (!path.ends_with(".ttf")) continue;
        std::string name;
        CHECK(readFontName(files::read(path).value_or(""), name).ok());
        CHECK(!name.empty());
        count++;
    }
    CHECK(count > 10);
}

TEST(a_font_travels_with_its_project) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    storage::UserFonts mine((temp.path / "mine").string()), yours((temp.path / "yours").string());
    std::string font, other, id, arrived;
    CHECK(mine.add(files::read(KORTAVO_SOURCES "/../fonts/Lobster.ttf").value_or(""), "", font).ok());
    CHECK(mine.add(files::read(KORTAVO_SOURCES "/../fonts/Anton.ttf").value_or(""), "", other).ok());
    timeline::Project project;
    timeline::TextContent text{.text = "Hi"};
    text.style.font = font;
    edit::addClip(project, text, 0, kSecond);
    CHECK(here.create(project, id).ok());
    Progress progress;
    const std::string package = (temp.path / "p.kortavo").string();
    CHECK(storage::packProject(here, mine, id, package, progress).ok() && storage::unpackProject(there, yours, package, progress, arrived).ok());
    CHECK_EQ(size_t{1}, yours.all().size());  // only what is used
    CHECK_EQ(font, yours.all().front().id);
    CHECK_EQ(std::string("Lobster"), yours.all().front().name);
}

TEST(a_copy_for_another_store_has_only_what_is_used) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    const std::string id = makeTrip(here);
    CHECK(files::write(files::join(here.mediaFolder(id), "unused.mp4"), "unused").ok());
    Progress progress;
    std::string copy;
    CHECK(storage::copyProject(here, id, there, "Style", progress, copy).ok());
    timeline::Project before, after;
    CHECK(here.load(id, before).ok() && there.load(copy, after).ok());
    CHECK_EQ(std::string("Style"), after.name);
    CHECK(before.tracks == after.tracks);
    CHECK(after.assets[0].path.starts_with(there.mediaFolder(copy)));
    CHECK_EQ(files::read(before.assets[0].path).value_or("-"), files::read(after.assets[0].path).value_or(""));
    CHECK_EQ(size_t{1}, files::entriesOf(there.mediaFolder(copy)).size());
    progress.cancel();
    CHECK(storage::copyProject(here, id, there, "Style", progress, copy).wasCancelled());
    CHECK_EQ(size_t{1}, there.list().size());
}

TEST(a_cut_or_strange_package_leaves_nothing) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    storage::UserFonts fonts((temp.path / "fonts").string());
    const std::string package = (temp.path / "trip.kortavo").string(), cut = (temp.path / "cut").string();
    Progress progress;
    CHECK(storage::packProject(here, fonts, makeTrip(here), package, progress).ok());
    const std::string whole = files::read(package).value_or("");
    std::string id;
    for (const size_t length : {size_t{0}, size_t{100}, size_t{600}, whole.size() / 2, whole.size() - 1024}) {
        CHECK(files::write(cut, whole.substr(0, length)).ok());
        CHECK(!storage::unpackProject(there, fonts, cut, progress, id).ok());
    }
    CHECK(files::write(cut, "PK a zip of something else" + std::string(2000, 'x')).ok());
    CHECK(!storage::unpackProject(there, fonts, cut, progress, id).ok());
    CHECK(there.list().empty());

    progress.cancel();
    CHECK(storage::unpackProject(there, fonts, package, progress, id).wasCancelled());
    CHECK(there.list().empty());
    CHECK(storage::packProject(here, fonts, here.list()[0].id, package, progress).wasCancelled());
    CHECK(!files::exists(package));
}

TEST(a_package_cannot_write_outside_of_its_project) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    storage::UserFonts fonts((temp.path / "fonts").string());
    timeline::Project project;
    CHECK(here.load(makeTrip(here), project).ok());
    const std::string bad = (temp.path / "bad").string();
    for (const std::string name : {"media/../../../evil.mp4", "../evil.mp4", "/tmp/kortavo-tests/evil.mp4", "media/.evil.mp4", "previews/evil.mp4"}) {
        project.assets[0].path = name;
        TarWriter tar(bad);
        CHECK(tar.add("project.json", storage::toJson(project)).ok());
        CHECK(tar.add(name, "evil").ok());
        CHECK(tar.finish().ok());
        Progress progress;
        std::string id;
        CHECK(storage::unpackProject(there, fonts, bad, progress, id).ok());  // the project opens, without that file
        CHECK(std::filesystem::is_empty(there.mediaFolder(id)));
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(temp.path)) CHECK(entry.path().filename().string().find("evil") == std::string::npos);
}

TEST(bodies_and_cameras_are_saved_with_their_files) {
    TempFolder temp;
    ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    storage::UserFonts fonts((temp.path / "fonts").string());
    timeline::Project project;
    std::string id;
    CHECK(here.create(project, id).ok());
    const std::string car = here.mediaFolder(id) + "/car.glb", skin = here.mediaFolder(id) + "/skin.png";
    CHECK(files::write(car, "car").ok() && files::write(skin, "skin").ok());
    const timeline::AssetId file = edit::addAsset(project, {.kind = timeline::AssetKind::Model, .path = car}), picture = edit::addAsset(project, {.kind = timeline::AssetKind::Image, .path = skin});
    edit::addClip(project, timeline::ModelContent{.form = "", .asset = file, .picture = picture, .shine = 0.7f}, 0, kSecond);
    timeline::CameraContent camera;
    camera.orbitY.addKey({0, -20, {}});
    camera.orbitY.addKey({kSecond, 20, {}});
    camera.depth = 1.5f;
    camera.lookX = -10;
    camera.lookY.addKey({0, 30, {}});
    edit::addClip(project, camera, 0, kSecond);
    here.removeUnusedMedia(id, project);
    CHECK(files::exists(car) && files::exists(skin));
    CHECK(here.save(id, project).ok());

    timeline::Project read;
    CHECK(here.load(id, read).ok());
    CHECK(read == project);
    Progress progress;
    const std::string package = (temp.path / "p.kortavo").string();
    std::string arrived;
    CHECK(storage::packProject(here, fonts, id, package, progress).ok() && storage::unpackProject(there, fonts, package, progress, arrived).ok());
    CHECK(there.load(arrived, read).ok());
    CHECK_EQ(size_t{2}, read.assets.size());
    CHECK(files::exists(read.assets[0].path));

    // A 3D file is no video, and a video no body.
    project.tracks[1].clips[0].content = timeline::MediaContent{.asset = file};
    CHECK(storage::fromJson(storage::toJson(project), read).ok());
    CHECK(std::none_of(read.tracks.begin(), read.tracks.end(), [](const auto& track) { return track.kind == timeline::TrackKind::Overlay && !track.clips.empty(); }));
}

TEST(marks_of_captions_stay_within_reason) {
    timeline::Project project;
    const std::string json = R"({"tracks": [{"id": 5, "kind": 3, "clips": [
        {"id": 7, "start": 0, "duration": 1000000, "content": {"kind": "text", "text": "a", "karaoke": 27, "style": {"markCorner": 9, "markSize": 1000, "markLine": -4}}},
        {"id": 8, "start": 2000000, "duration": 1000000, "content": {"kind": "text", "text": "b", "karaoke": 2}}]}]})";
    CHECK(fromJson(json, project).ok());
    const auto& clips = project.tracks.back().clips;
    const auto &wild = *clips[0].as<timeline::TextContent>(), &old = *clips[1].as<timeline::TextContent>();
    CHECK(wild.karaoke == timeline::Karaoke::RiseFall);
    CHECK(wild.style.markCorner <= 1 && wild.style.markSize <= 3 && wild.style.markLine >= 0);
    CHECK(old.karaoke == timeline::Karaoke::Box && old.style == timeline::TextStyle{});  // of an older version: as it was
}

TEST(a_green_screen_of_an_older_project_stays_as_it_was) {
    samples::ThreeClips s;
    s.project.clip(s.a)->look.chroma.on = true;
    auto json = nlohmann::json::parse(toJson(s.project));
    for (auto& clip : json["tracks"][0]["clips"]) {
        const bool on = clip["look"]["chroma"]["on"];
        clip["look"]["chroma"] = {{"on", on}, {"color", 0x00C83CFFu}, {"reach", 0.35}, {"softness", 0.1}};
    }
    timeline::Project read;
    CHECK(fromJson(json.dump(), read).ok());
    const auto &used = read.main().clips[0].look.chroma, &unused = read.main().clips[1].look.chroma;
    CHECK(used.method == timeline::KeyMethod::Exact && used.reach.base() == 0.35f && used.softness.base() == 0.1f);
    CHECK(unused == timeline::ChromaKeyOf<timeline::Animated>{});
}

TEST(kept_colors_come_back) {
    const std::string path = (std::filesystem::temp_directory_path() / "kortavo-colors.json").string();
    std::filesystem::remove(path);
    PreferencesFile(path).change([](Preferences& p) { p.colors = {0x123456, 0xFFFFFF}; });
    CHECK(PreferencesFile(path).get().colors == std::vector<uint32_t>({0x123456, 0xFFFFFF}));
    CHECK(files::write(path, R"({"colors": [1, -4, "red", 99999999999, 2]})").ok());
    CHECK(PreferencesFile(path).get().colors == std::vector<uint32_t>({1, 2}));
    std::filesystem::remove(path);
}

TEST(thickness_is_saved_and_strange_values_are_not_believed) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{.text = "a"}, 0, kSecond);
    const timeline::SolidOf<timeline::Animated> solid{.depth = 0.3f, .taper = -0.5f, .side = timeline::SolidSide::Neon, .back = timeline::SolidBack::Readable, .sideColor = {1, 2, 3}};
    project.clip(id)->look.solid = solid;
    timeline::Project again;
    CHECK(fromJson(toJson(project), again).ok());
    CHECK(again.clip(id)->look.solid == solid);
    timeline::Project strange;
    CHECK(fromJson(R"({"tracks": [{"id": 5, "kind": 3, "clips": [{"id": 7, "start": 0, "duration": 1000000, "look": {"solid": {"side": 99, "back": -3, "depth": 0.1}},
        "content": {"kind": "text", "text": "a"}}]}]})", strange).ok());
    const auto& kept = strange.tracks.back().clips.front().look.solid;
    CHECK(static_cast<int>(kept.side) <= 4 && static_cast<int>(kept.back) >= 0);
}
