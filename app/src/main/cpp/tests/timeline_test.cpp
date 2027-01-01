#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

#include "check.h"
#include "samples.h"
#include "timeline/properties.h"

using namespace kortavo;
using namespace kortavo::timeline;

TEST(a_value_without_keyframes_stands_still) {
    Animated value = 0.5f;
    CHECK_EQ(0.5f, value.at(0));
    value.set(kSecond, 0.7f);
    CHECK_EQ(0.7f, value.at(99 * kSecond));
    CHECK(!value.isAnimated());
}

TEST(a_value_moves_through_its_keyframes) {
    Animated value;
    value.addKey({2 * kSecond, 1, easingNamed("linear")});
    value.addKey({0, 0, easingNamed("linear")});
    CHECK_EQ(0.5f, value.at(kSecond));
    CHECK_EQ(1.0f, value.at(5 * kSecond));
    // Moving a slider on a keyframe changes that keyframe, elsewhere it makes one.
    value.set(2 * kSecond + 1000, 3);
    CHECK_EQ(size_t{2}, value.keys().size());
    value.set(kSecond, 9);
    CHECK_EQ(size_t{3}, value.keys().size());
}

namespace {

// Four moments that are not equally far apart, and turn back once.
Animated bentWay() {
    Animated value;
    value.addKey({0, 0, {}});
    value.addKey({kSecond, 1, {}});
    value.addKey({3 * kSecond, 3, {}});
    value.addKey({4 * kSecond, 1, {}});
    value.setEasings(easingNamed("glide"));
    for (const Micros at : {Micros{0}, kSecond, 3 * kSecond, 4 * kSecond}) value.setBend(at, {Bend::Turn::Round});
    return value;
}
float speedOf(const Animated& value, Micros at) { return (value.at(at + kSecond / 100) - value.at(at)) * 100; }

}  // namespace

TEST(a_round_way_has_no_corner_and_no_stop) {
    const Animated value = bentWay();
    CHECK_EQ(1.0f, value.at(kSecond));
    CHECK_EQ(3.0f, value.at(3 * kSecond));
    for (const Micros at : {kSecond, 3 * kSecond}) CHECK(std::fabs(speedOf(value, at) - speedOf(value, at - kSecond / 100)) < 0.1f);
    CHECK(speedOf(value, kSecond) > 0.5f);
    CHECK(std::fabs(speedOf(value, 0)) < 0.1f && std::fabs(speedOf(value, 4 * kSecond - kSecond / 100)) < 0.1f);
}

TEST(a_cut_does_not_change_how_a_bent_way_goes) {
    const Animated value = bentWay();
    for (const Micros cut : {kSecond / 2, 2 * kSecond, 3 * kSecond, 3 * kSecond + kSecond / 3}) {
        const Animated left = value.until(cut), right = value.from(cut);
        for (Micros at = 0; at <= 4 * kSecond; at += kSecond / 10) {
            CHECK(std::fabs(value.at(at) - (at < cut ? left.at(at) : right.at(at - cut))) < 0.005f);
        }
    }
}

TEST(a_new_keyframe_goes_on_as_those_around_it) {
    Animated value = bentWay();
    value.set(2 * kSecond, 5);
    value.set(6 * kSecond, 2);
    for (const Micros at : {2 * kSecond, 4 * kSecond, 6 * kSecond}) CHECK(value.keyAt(at)->bend.turn == Bend::Turn::Round && value.keyAt(at)->easing == easingNamed("glide"));
    CHECK(std::fabs(speedOf(value, 4 * kSecond) - speedOf(value, 4 * kSecond - kSecond / 100)) < 0.1f);
    Animated straight;
    straight.addKey({0, 0, {}});
    straight.set(kSecond, 1);
    CHECK(straight.keys().back() == (Keyframe{kSecond, 1, {}}));
}

TEST(cutting_an_animation_keeps_the_value_at_the_cut) {
    Animated value;
    value.addKey({0, 0, easingNamed("linear")});
    value.addKey({4 * kSecond, 8, easingNamed("linear")});
    const Animated left = value.until(kSecond), right = value.from(kSecond);
    CHECK_EQ(2.0f, left.at(kSecond));
    CHECK_EQ(2.0f, right.at(0));
    CHECK_EQ(8.0f, right.at(3 * kSecond));
}

TEST(a_clip_knows_where_it_is_in_its_file) {
    MediaContent media;
    media.sourceStart = 2 * kSecond;
    media.speed = 2;
    CHECK_EQ(8 * kSecond, sourceTimeAt(media, 3 * kSecond));
    media.frozen = true;
    CHECK_EQ(2 * kSecond, sourceTimeAt(media, 3 * kSecond));
}

TEST(easings_begin_and_end_where_the_keyframes_are) {
    std::set<std::string_view> ids;
    for (const EasingEntry& entry : easings()) {
        CHECK(ids.insert(entry.id).second);
        CHECK(std::fabs(entry.easing.at(0)) < 0.001f);
        CHECK(std::fabs(entry.easing.at(1) - 1) < 0.001f);
        CHECK(easingNamed(entry.id) == entry.easing);
    }
    CHECK(easingNamed("over").at(0.7f) > 1);  // it goes past the goal and comes back
    CHECK_EQ(0.0f, easingNamed("hold").at(0.99f));
}

TEST(a_keyframe_moves_but_not_over_its_neighbours) {
    Animated value;
    for (const int second : {0, 1, 3}) value.addKey({second * kSecond, static_cast<float>(second), {}});
    CHECK_EQ(2 * kSecond, value.moveKey(kSecond, 2 * kSecond));
    CHECK(value.moveKey(2 * kSecond, 9 * kSecond) < 3 * kSecond);
    CHECK_EQ(size_t{3}, value.keys().size());
    CHECK_EQ(1.0f, value.keys()[1].value);
}

TEST(a_keyframe_without_room_stays_where_it_is) {
    Animated value;
    for (const int second : {0, 1, 2}) value.addKey({second * kSecond, static_cast<float>(second), {}});
    value.retime([](Micros at) { return at / 50; });  // as when a clip gets very fast
    for (const Micros to : {Micros{0}, kSecond / 50, kSecond}) {
        value.moveKey(kSecond / 50, to);
        CHECK(std::is_sorted(value.keys().begin(), value.keys().end(), [](const auto& a, const auto& b) { return a.at < b.at; }));
        CHECK_EQ(1.0f, value.keys()[1].value);
    }
}

TEST(an_easing_belongs_to_the_way_between_two_keyframes) {
    Animated value;
    value.addKey({kSecond, 0, {}});
    value.addKey({3 * kSecond, 1, {}});
    CHECK(value.segmentAt(0) == nullptr && value.segmentAt(4 * kSecond) == nullptr);
    value.setEasing(2 * kSecond, easingNamed("hold"));
    CHECK_EQ(0.0f, value.at(3 * kSecond - 1000));
    CHECK_EQ(kSecond, value.before(2 * kSecond)->at);
    CHECK_EQ(3 * kSecond, value.after(2 * kSecond)->at);
    CHECK(value.after(3 * kSecond) == nullptr);
}

TEST(every_number_that_moves_is_in_the_table_once) {
    std::set<std::string_view> ids;
    Clip clip;
    clip.content = ShapeContent{};
    std::set<const Animated*> found;
    for (const Property& entry : properties()) {
        CHECK(ids.insert(entry.id).second);
        CHECK(entry.from < entry.to && entry.neutral >= entry.from && entry.neutral <= entry.to);
        if (const Animated* value = entry.of(std::as_const(clip))) CHECK(found.insert(value).second);
        CHECK(&property(entry.id) == &entry);
    }
    CHECK(found.contains(&clip.as<ShapeContent>()->trimTo));
}

TEST(a_number_that_is_none_is_not_kept) {
    timeline::Animated value(2);
    value.set(0, std::numeric_limits<float>::quiet_NaN());
    value.addKey({kSecond, std::numeric_limits<float>::infinity(), {}});
    CHECK_EQ(2.0f, value.at(kSecond));
    CHECK(!value.isAnimated());
}

TEST(the_first_picture_is_of_the_media_that_is_there) {
    Project project;
    CHECK(!firstPicture(project));
    const AssetId song = edit::addAsset(project, samples::music());
    const AssetId car = edit::addAsset(project, samples::video("car.mp4")), boat = edit::addAsset(project, samples::video("boat.mp4"));
    project.tracks.push_back(Track{.id = project.newId<TrackId>(), .kind = TrackKind::Audio});
    project.tracks.push_back(Track{.id = project.newId<TrackId>(), .kind = TrackKind::Overlay});
    const auto show = [&](Track& track, AssetId asset, Micros from) {
        Clip clip;
        clip.id = project.newId<ClipId>();
        clip.duration = kSecond;
        clip.content = MediaContent{asset, from, 1, true, false};
        track.clips = {clip};
    };
    show(project.tracks[1], song, 0);
    CHECK(!firstPicture(project));
    show(project.tracks[2], boat, 2 * kSecond);
    CHECK(firstPicture(project)->asset->id == boat);
    CHECK_EQ(2 * kSecond, firstPicture(project)->time);
    show(project.main(), car, 0);
    CHECK(firstPicture(project)->asset->id == car);
    project.main().clips.clear();
    CHECK(firstPicture(project)->asset->id == boat);
}

TEST(a_speed_curve_finds_places_and_times) {
    const SpeedCurve curve{{kSecond, 1}, {3 * kSecond, 4}, {5 * kSecond, 0.5}};
    CHECK_EQ(1.0, speedAt(curve, 0));
    CHECK(std::fabs(speedAt(curve, 2e6) - 2.5) < 1e-9);
    CHECK_EQ(0.5, speedAt(curve, 9e6));
    CHECK(std::fabs(timeBetween(curve, 0, 1e6) - 1e6) < 1e-3);
    CHECK(std::fabs(timeBetween(curve, 5e6, 6e6) - 2e6) < 1e-3);
    // As if it were added up in small steps.
    double sum = 0;
    for (double place = 0.5; place < 6e6; place += 100) sum += 100 / speedAt(curve, place + 50);
    CHECK(std::fabs(timeBetween(curve, 0.5, 6e6 + 0.5) - sum) < 50);
    for (double from = -1e6; from < 7e6; from += 3e5) {
        for (double time = -3e6; time < 5e6; time += 7e5) CHECK(std::fabs(timeBetween(curve, from, placeAfter(curve, from, time)) - time) < 0.01);
    }
}

TEST(a_speed_curve_from_a_file_is_repaired) {
    const SpeedCurve curve = repaired({{5, 100}, {0, std::nan("")}, {-kSecond, -2}, {6, 1}, {kSecond, 2}});
    CHECK(curve == (SpeedCurve{{-kSecond, kSlowest}, {5, kFastest}, {kSecond, 2}}));
}
