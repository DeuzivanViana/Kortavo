#include "check.h"
#include "edit/groups.h"
#include "edit/operations.h"
#include "edit/places.h"
#include "samples.h"
#include "storage/project_json.h"

using namespace kortavo;
using timeline::AssetId;
using timeline::ClipId;
using timeline::MediaContent;

namespace {

const MediaContent& mediaOf(const timeline::Project& project, ClipId id) { return *project.clip(id)->as<MediaContent>(); }

timeline::Asset photo() { return {AssetId::None, timeline::AssetKind::Image, "photo.jpg", "photo.jpg", 0, 1000, 1000, false}; }

}  // namespace

TEST(pieces_of_one_stretch_are_one_place) {
    timeline::Project project;
    const AssetId one = edit::addAsset(project, samples::video("one.mp4")), two = edit::addAsset(project, samples::video("two.mp4"));
    const ClipId a = edit::insertIntoMain(project, one, 0);
    const ClipId b = edit::insertIntoMain(project, two, 100 * kSecond);
    CHECK(edit::split(project, a, 4 * kSecond).ok());
    std::vector<edit::Place> places = edit::placesOf(project);
    CHECK_EQ(size_t{2}, places.size());
    CHECK_EQ(size_t{2}, places[0].clips.size());
    CHECK_EQ(10 * kSecond, places[0].length());
    CHECK_EQ(10 * kSecond, places[1].start);
    // Another part of the same file is another place.
    ClipId right = ClipId::None;
    CHECK(edit::split(project, b, 13 * kSecond, &right).ok());
    edit::trimStart(project, right, 15 * kSecond);
    CHECK_EQ(size_t{3}, edit::placesOf(project).size());
    // What is locked stays as it is.
    project.clip(b)->locked = true;
    CHECK_EQ(size_t{2}, edit::placesOf(project).size());
}

TEST(a_place_is_filled_without_moving_a_cut) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4")), 0);
    ClipId right = ClipId::None;
    CHECK(edit::split(project, a, 4 * kSecond, &right).ok());
    const std::vector<timeline::Track> before = project.tracks;
    const edit::Place place = edit::placesOf(project).front();

    const AssetId longer = edit::addAsset(project, samples::video("long.mp4", 60 * kSecond));
    CHECK(edit::fillPlace(project, place, longer).ok());
    CHECK(mediaOf(project, a).asset == longer && mediaOf(project, right).asset == longer);
    CHECK_EQ(4 * kSecond, mediaOf(project, right).sourceStart);
    CHECK_EQ(1.0, mediaOf(project, right).speed);

    // A short one is slowed down until it is long enough.
    const AssetId brief = edit::addAsset(project, samples::video("short.mp4", 5 * kSecond));
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), brief).ok());
    CHECK_EQ(0.5, mediaOf(project, a).speed);
    CHECK_EQ(2 * kSecond, mediaOf(project, right).sourceStart);
    for (size_t i = 0; i < 2; i++) {
        const timeline::Clip& clip = project.main().clips[i];
        CHECK(clip.start == before[0].clips[i].start && clip.duration == before[0].clips[i].duration);
        CHECK(*timeline::longestFor(project, clip) >= clip.duration);
    }

    // One that is much too short changes nothing, and neither does a sound.
    const std::vector<timeline::Track> filled = project.tracks;
    CHECK(!edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::video("blink.mp4", kSecond / 5))).ok());
    CHECK(!edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::music())).ok());
    CHECK(project.tracks == filled);

    // Over a photo to a video again.
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, photo())).ok());
    CHECK_EQ(size_t{1}, edit::placesOf(project).size());
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), longer).ok());
    CHECK_EQ(before[0].clips[1].duration, project.clip(right)->duration);
}

TEST(a_place_keeps_the_way_its_speed_changes) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4", 20 * kSecond)), 0);
    CHECK(edit::split(project, a, 5 * kSecond, nullptr).ok());
    edit::remove(project, a);
    const ClipId clip = project.main().clips.front().id;
    edit::setSpeedCurve(project, clip, {{5 * kSecond, 1}, {10 * kSecond, 3}, {15 * kSecond, 1}});
    const timeline::Clip before = *project.clip(clip);
    const auto& old = *before.as<timeline::MediaContent>();
    const Micros middle = before.duration / 2;
    const double fast = timeline::speedAt(old, middle);
    const Micros shown = timeline::sourceTimeAt(old, middle) - old.sourceStart;

    // The same part of a file as long, from its beginning.
    timeline::Project same = project;
    CHECK(edit::fillPlace(same, edit::placesOf(same).front(), edit::addAsset(same, samples::video("two.mp4", 20 * kSecond))).ok());
    const auto& filled = mediaOf(same, clip);
    CHECK_EQ(before.duration, same.clip(clip)->duration);
    CHECK_EQ(Micros{0}, filled.sourceStart);
    CHECK(std::abs(timeline::speedAt(filled, middle) - fast) < 0.01);
    CHECK(std::abs(timeline::sourceTimeAt(filled, middle) - shown) < kSecond / 100);

    // Of one half as long everything is half as fast, and it lasts to the end.
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::video("short.mp4", 7'500'000))).ok());
    const auto& slow = mediaOf(project, clip);
    CHECK(std::abs(timeline::speedAt(slow, middle) - fast / 2) < 0.01);
    CHECK(timeline::sourceTimeAt(slow, before.duration) <= 7'500'000 + kSecond / 100);
}

TEST(a_part_that_was_cut_away_does_not_make_a_video_too_short) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4")), 0);
    edit::setSpeedCurve(project, a, {{0, 0.1}, {kSecond, 0.1}, {2 * kSecond, 1}, {10 * kSecond, 1}});
    const timeline::Clip& whole = *project.clip(a);
    // Where the file is at 5 s, long after the slow part.
    const auto cut = whole.start + static_cast<Micros>(timeline::timeBetween(mediaOf(project, a).curve, 0, 5e6));
    ClipId right = ClipId::None;
    CHECK(edit::split(project, a, cut, &right).ok());
    edit::remove(project, a);
    const Micros duration = project.clip(right)->duration;
    const AssetId brief = edit::addAsset(project, samples::video("short.mp4", 4'900'000));
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), brief).ok());
    const MediaContent& filled = mediaOf(project, right);
    CHECK_EQ(duration, project.clip(right)->duration);
    for (const Micros at : {Micros{0}, duration / 2, duration}) CHECK(std::abs(timeline::speedAt(filled, at) - 0.98) < 0.001);
    CHECK(std::abs(timeline::sourceTimeAt(filled, duration) - 4'900'000) < kSecond / 100);
    CHECK(timeline::repaired(filled.curve) == filled.curve);

    // What is seen still must not get too slow.
    CHECK(!edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::video("blink.mp4", kSecond / 5))).ok());
}

TEST(a_cut_within_a_change_of_speed_keeps_it_when_the_place_is_filled) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4")), 0);
    edit::setSpeedCurve(project, a, {{0, 0.2}, {10 * kSecond, 2}});
    ClipId right = ClipId::None;
    CHECK(edit::split(project, a, project.clip(a)->duration / 2, &right).ok());
    edit::remove(project, a);
    const MediaContent before = mediaOf(project, right);
    const Micros duration = project.clip(right)->duration, length = edit::placesOf(project).front().length();
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::video("short.mp4", length / 2))).ok());
    for (const Micros at : {Micros{0}, duration / 3, duration}) {
        CHECK(std::abs(timeline::speedAt(mediaOf(project, right), at) - timeline::speedAt(before, at) / 2) < 0.001);
    }
}

TEST(a_sudden_change_of_speed_in_a_filled_place_is_there_after_saving) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4")), 0);
    edit::setSpeedCurve(project, a, {{0, 1}, {5 * kSecond, 1}, {5 * kSecond + timeline::kSpeedPointRoom, 4}, {10 * kSecond, 4}});
    CHECK(edit::fillPlace(project, edit::placesOf(project).front(), edit::addAsset(project, samples::video("short.mp4", 9 * kSecond))).ok());
    const MediaContent& filled = mediaOf(project, a);
    CHECK_EQ(size_t{4}, filled.curve.size());
    CHECK(std::abs(timeline::sourceTimeAt(filled, project.clip(a)->duration) - 9 * kSecond) < kSecond / 100);
    timeline::Project read;
    CHECK(storage::fromJson(storage::toJson(project), read).ok());
    CHECK(mediaOf(read, a).curve == filled.curve);
}

TEST(sound_taken_out_of_a_video_goes_with_it) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4")), 0);
    ClipId sound = ClipId::None;
    CHECK(edit::detachAudio(project, a, &sound).ok());
    std::vector<edit::Place> places = edit::placesOf(project);
    CHECK_EQ(size_t{1}, places.size());
    const AssetId next = edit::addAsset(project, samples::video("two.mp4"));
    CHECK(edit::fillPlace(project, places[0], next).ok());
    CHECK(mediaOf(project, sound).asset == next && !project.clip(sound)->sound.muted);
    CHECK(edit::fillPlace(project, edit::placesOf(project)[0], edit::addAsset(project, samples::video("mute.mp4", 10 * kSecond, false))).ok());
    CHECK(project.clip(sound)->sound.muted);
}

TEST(texts_that_say_the_same_are_written_together_also_in_groups) {
    timeline::Project project;
    const ClipId a = edit::insertIntoMain(project, edit::addAsset(project, samples::video("one.mp4", 20 * kSecond)), 0);
    (void)a;
    const ClipId one = edit::addClip(project, timeline::TextContent{.text = "Title"}, 2 * kSecond, kSecond);
    const ClipId two = edit::addClip(project, timeline::TextContent{.text = "Title"}, 5 * kSecond, kSecond);
    const ClipId other = edit::addClip(project, timeline::TextContent{.text = "End"}, kSecond, kSecond / 2);
    ClipId group = ClipId::None;
    CHECK(edit::makeGroup(project, {two, other}, "Group", &group).ok());
    const std::vector<edit::TextPlace> texts = edit::textPlacesOf(project);
    CHECK_EQ(size_t{2}, texts.size());
    CHECK_EQ(std::string("End"), texts[0].text);
    CHECK_EQ(kSecond, texts[0].start);
    CHECK_EQ(size_t{2}, texts[1].clips.size());
    edit::writePlace(project, texts[1].clips, "Holiday");
    CHECK_EQ(std::string("Holiday"), project.clip(one)->as<timeline::TextContent>()->text);
    CHECK_EQ(size_t{2}, edit::textPlacesOf(project)[1].clips.size());
    CHECK_EQ(std::string("Holiday"), edit::textPlacesOf(project)[1].text);
}
