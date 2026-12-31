#include <algorithm>
#include <cmath>
#include <set>

#include "check.h"
#include "edit/groups.h"
#include "edit/masks.h"
#include "edit/points.h"
#include "render/scopes.h"
#include "render/frame_plan.h"
#include "samples.h"
#include "timeline/properties.h"

using namespace kortavo;
using namespace kortavo::render;

namespace {

const Layer& layerAt(const FramePlan& plan, size_t step) { return std::get<DrawLayer>(plan.steps.at(step)).layer; }

template <typename Entries>
bool idsAreUnique(const Entries& entries) {
    std::set<std::string_view> ids;
    for (const auto& entry : entries) {
        if (entry.id.empty() || entry.label.empty() || !ids.insert(entry.id).second) return false;
    }
    return !ids.empty();
}

}  // namespace

TEST(a_wide_video_fits_a_tall_canvas) {
    samples::ThreeClips s;
    const Layer layer = layerAt(planFrame(s.project, 12 * kSecond), 0);
    CHECK(layer.clip == s.b);
    CHECK_EQ(2 * kSecond, std::get<MediaSource>(layer.source).time);
    CHECK(std::fabs(layer.width - 9.0f / 16) < 0.001f);
    CHECK(std::fabs(layer.height - layer.width * 9 / 16) < 0.001f);
}

TEST(a_cropped_picture_fills_the_canvas_again) {
    samples::ThreeClips s;
    s.project.canvas = {16, 9, {}, 0};
    s.project.clip(s.a)->look.crop = {0.25f, 0.25f, 0.25f, 0.25f};
    const Layer layer = layerAt(planFrame(s.project, 0), 0);
    CHECK(std::fabs(layer.height - 1) < 0.001f);
}

TEST(layers_that_touch_go_over_into_each_other) {
    samples::ThreeClips s;
    const auto file = edit::addAsset(s.project, samples::video("b.mp4", 4 * kSecond));
    const timeline::ClipId first = edit::addMedia(s.project, file, 2 * kSecond), second = edit::addMedia(s.project, file, 6 * kSecond);
    edit::setAllTransitions(s.project, first, "dissolve", kSecond);
    CHECK(s.project.clip(second)->transition.id.empty() && s.project.main().clips[0].transition.id.empty());
    const FramePlan plan = planFrame(s.project, 6 * kSecond);
    const auto& transition = std::get<DrawTransition>(plan.steps.at(1));
    CHECK(transition.isOver && transition.from.clip == first && transition.to.clip == second && transition.progress == 0.5f);
    CHECK(std::holds_alternative<DrawLayer>(planFrame(s.project, 7 * kSecond).steps.at(1)));
    // One that became very short has less time for it.
    s.project.clip(second)->duration = kSecond / 2;
    CHECK(std::holds_alternative<DrawLayer>(planFrame(s.project, 6 * kSecond + kSecond * 3 / 10).steps.at(1)));
    // Apart there is no transition.
    edit::moveTo(s.project, second, 9 * kSecond);
    CHECK_EQ(Micros{0}, edit::longestTransition(s.project, first));
    CHECK(std::holds_alternative<DrawLayer>(planFrame(s.project, 6 * kSecond - kSecond / 4).steps.at(1)));
    CHECK_EQ(size_t{1}, planFrame(s.project, 6 * kSecond).steps.size());
}

TEST(both_clips_are_drawn_around_a_cut_with_a_transition) {
    samples::ThreeClips s;
    edit::setTransition(s.project, s.a, "dissolve", kSecond);
    const FramePlan plan = planFrame(s.project, 10 * kSecond);
    const auto& transition = std::get<DrawTransition>(plan.steps.at(0));
    CHECK_EQ(0.5f, transition.progress);
    CHECK(transition.from.clip == s.a && transition.to.clip == s.b);
    // Before its start a clip shows its first frame, as its file begins there.
    const FramePlan early = planFrame(s.project, 10 * kSecond - 400'000);
    CHECK_EQ(Micros{0}, std::get<MediaSource>(std::get<DrawTransition>(early.steps.at(0)).to.source).time);
    CHECK(std::holds_alternative<DrawLayer>(planFrame(s.project, 11 * kSecond).steps.at(0)));
    CHECK_EQ(size_t{2}, neededFrames(plan).size());
}

TEST(layers_are_drawn_in_the_order_of_their_tracks) {
    samples::ThreeClips s;
    edit::addClip(s.project, timeline::TextContent{"title", {}, {}, {}}, 0, kSecond);
    edit::addClip(s.project, timeline::EffectContent{}, 0, kSecond);
    edit::addMedia(s.project, s.project.assets[0].id, 0);
    const FramePlan plan = planFrame(s.project, kSecond / 2);
    CHECK_EQ(size_t{4}, plan.steps.size());
    CHECK(std::holds_alternative<MediaSource>(layerAt(plan, 1).source));
    CHECK(std::holds_alternative<ApplyEffect>(plan.steps[2]));
    CHECK(std::holds_alternative<TextSource>(layerAt(plan, 3).source));
    s.project.tracks[1].hidden = true;
    CHECK_EQ(size_t{3}, planFrame(s.project, kSecond / 2).steps.size());
}

TEST(clips_come_and_go_with_their_movements) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{"abcd", {}, {}, {}}, 0, 4 * kSecond);
    timeline::Motion& motion = project.clip(id)->look.motion;
    motion.in = "fade";
    motion.out = "type";
    motion.inTime = motion.outTime = kSecond;
    CHECK_EQ(0.5f, layerAt(planFrame(project, kSecond / 2), 0).opacity);
    CHECK_EQ(1.0f, layerAt(planFrame(project, 2 * kSecond), 0).opacity);
    CHECK_EQ(size_t{2}, std::get<TextSource>(layerAt(planFrame(project, 3 * kSecond + kSecond / 2), 0).source).characters);
}

TEST(every_entrance_ends_where_the_clip_is) {
    for (const EntranceEntry& entrance : entrances()) {
        Pose pose;
        entrance.pose(0, {3, 7}, pose);
        CHECK(std::fabs(pose.x) + std::fabs(pose.y) + std::fabs(pose.scale - 1) + std::fabs(pose.rotation) + std::fabs(pose.opacity - 1) < 0.001f);
        CHECK(pose.tiltX == 0 && pose.tiltY == 0 && pose.blur == 0 && pose.shown == 1 && pose.letters == 1);
        CHECK(pose.slipX == 0 && pose.slipY == 0 && std::fabs(pose.stretchX - 1) + std::fabs(pose.stretchY - 1) < 0.001f && pose.lean == 0);
        CHECK(pose.flash == 0 && pose.split == 0 && pose.blocks == 0 && pose.dissolved == 0 && pose.scrambled == 0);
    }
}

TEST(every_entrance_begins_unseen_or_somewhere_else) {
    for (const EntranceEntry& entrance : entrances()) {
        for (int number = 0; number < 5; number++) {
            Pose pose;
            entrance.pose(1, {number, 5}, pose);
            const bool isUnseen = pose.opacity < 0.1f || pose.scale * pose.stretchX * pose.stretchY < 0.01f || pose.shown <= 0 || pose.letters <= 0 || pose.dissolved >= 1;
            CHECK(isUnseen || std::fabs(pose.slipX) + std::fabs(pose.slipY) >= 1);
        }
    }
}

TEST(what_only_words_and_letters_can_do_is_not_asked_of_a_clip) {
    size_t ofTexts = 0;
    for (const EntranceEntry& entrance : entrances()) {
        ofTexts += entrance.textOnly ? 1 : 0;
        if (entrance.unit != Unit::Whole) {
            CHECK(entrance.textOnly);
            continue;
        }
        for (const float away : {0.2f, 0.5f, 0.8f}) {
            Pose pose, plain;
            entrance.pose(away, {}, pose);
            CHECK(pose.slipX == plain.slipX && pose.slipY == plain.slipY && pose.stretchX == plain.stretchX && pose.stretchY == plain.stretchY && pose.lean == plain.lean);
            CHECK(pose.flash == plain.flash && pose.split == plain.split && pose.blocks == plain.blocks && pose.dissolved == plain.dissolved);
        }
    }
    CHECK(ofTexts >= 60);
}

TEST(words_take_turns_in_many_orders) {
    const auto turn = [](Order order, int number) { return turnOf(order, {number, 5}); };
    CHECK(turn(Order::Forward, 0) == 0 && turn(Order::Forward, 4) == 1 && turn(Order::Backward, 4) == 0);
    CHECK(turn(Order::FromMiddle, 2) == 0 && turn(Order::FromMiddle, 0) == 1 && turn(Order::FromEnds, 0) == 0);
    CHECK(turn(Order::Together, 3) == 0);
    for (int i = 0; i < 5; i++) CHECK(turn(Order::Mixed, i) >= 0 && turn(Order::Mixed, i) <= 1);
    CHECK_EQ(0.0f, turnOf(Order::Mixed, {}));
}

TEST(letters_come_when_their_word_is_said) {
    timeline::Project project;
    timeline::TextContent text{"ab cd", {}, timeline::Karaoke::OneByOne, {{"ab", 0, kSecond}, {"cd", kSecond, 2 * kSecond}}};
    const auto id = edit::addClip(project, text, 0, 3 * kSecond);
    project.clip(id)->look.motion.in = "letters-fade";
    const Layer first = layerAt(planFrame(project, kSecond * 9 / 10), 0), all = layerAt(planFrame(project, 2 * kSecond), 0);
    CHECK_EQ(size_t{4}, first.letters.size());
    CHECK(first.letters[1].opacity == 1 && first.letters[2].opacity == 0);
    CHECK(all.letters[3] == Pose{});
}

TEST(a_text_is_decoded_letter_by_letter) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{"olá mundo", {}, {}, {}}, 0, 4 * kSecond);
    project.clip(id)->look.motion.in = "decode";
    project.clip(id)->look.motion.inTime = kSecond;
    const auto textAt = [&](Micros time) { return std::get<TextSource>(layerAt(planFrame(project, time), 0).source).text; };
    CHECK(textAt(kSecond / 2).starts_with("olá "));
    CHECK(textAt(kSecond / 2) != "olá mundo");
    CHECK_EQ(std::string("olá mundo"), textAt(kSecond));
}

TEST(captions_know_the_word_being_said) {
    timeline::Project project;
    timeline::TextContent text{"one two three", {}, timeline::Karaoke::Color, {}};
    text.words = {{"one", 0, kSecond}, {"two", kSecond, 2 * kSecond}, {"three", 2 * kSecond, 3 * kSecond}};
    edit::addClip(project, text, 0, 3 * kSecond);
    CHECK_EQ(1, std::get<TextSource>(layerAt(planFrame(project, kSecond + 1), 0).source).spokenWord);
}

TEST(every_way_to_show_the_word_being_said_has_its_entry) {
    for (size_t i = 0; i < spokenWays().size(); i++) {
        CHECK_EQ(i, static_cast<size_t>(spokenWays()[i].karaoke));
        CHECK(findSpokenWay(spokenWays()[i].id) == &spokenWays()[i]);
    }
}

TEST(no_two_looks_for_the_word_being_said_differ_only_in_color) {
    std::vector<timeline::Karaoke> ways;
    for (const TextPresetEntry& entry : textPresets()) {
        if (!isSpokenLook(entry)) continue;
        timeline::Clip clip;
        clip.content = timeline::TextContent{"abc", {}, {}, {}};
        entry.apply(*clip.as<timeline::TextContent>(), clip.look.motion);
        ways.push_back(clip.as<timeline::TextContent>()->karaoke);
    }
    CHECK_EQ(spokenWays().size() - 3, ways.size());  // all but Off, Color and One by one
    std::sort(ways.begin(), ways.end());
    CHECK(std::adjacent_find(ways.begin(), ways.end()) == ways.end());
}

TEST(every_way_leaves_a_word_alone_before_it_is_said_and_whole_after) {
    for (const SpokenEntry& way : spokenWays()) {
        timeline::Project project;
        edit::addClip(project, timeline::TextContent{"one two", {}, way.karaoke, {{"one", 0, kSecond}, {"two", 2 * kSecond, 3 * kSecond}}}, 0, 6 * kSecond);
        const auto posesAt = [&](Micros time) {
            const Layer layer = layerAt(planFrame(project, time), 0);
            return way.letter != nullptr ? layer.letters : layer.words;
        };
        const bool moves = way.pose != nullptr || way.letter != nullptr;
        CHECK_EQ(moves, !posesAt(kSecond / 20).empty());
        if (!moves) continue;
        // This one hides it until then.
        CHECK_EQ(way.karaoke == timeline::Karaoke::Secret, posesAt(kSecond * 3 / 2).back().blur > 0.5f);
        if (way.karaoke != timeline::Karaoke::Secret) CHECK(posesAt(kSecond * 3 / 2).back() == Pose{});
        bool moved = false;
        for (Micros time = 0; time < 6 * kSecond; time += kSecond / 60) {
            const Pose pose = posesAt(time).back();
            CHECK(std::isfinite(pose.x) && std::isfinite(pose.y) && std::isfinite(pose.scale) && pose.scale > 0 && pose.opacity > 0);
            moved = moved || !(pose == Pose{});
        }
        CHECK(moved);
        if (way.karaoke != timeline::Karaoke::RiseFall) CHECK(std::fabs(posesAt(5 * kSecond).back().scale - 1) < 0.01f && std::fabs(posesAt(5 * kSecond).back().x) < 0.01f);
    }
}

TEST(a_mark_slides_to_the_next_word_in_a_few_steps_and_letters_are_typed) {
    timeline::Project project;
    timeline::TextContent text{"four words", {}, timeline::Karaoke::Slide, {{"four", 0, kSecond}, {"words", kSecond, 2 * kSecond}}};
    const auto id = edit::addClip(project, text, 0, 3 * kSecond);
    const auto sourceAt = [&](Micros time) { return std::get<TextSource>(layerAt(planFrame(project, time), 0).source); };
    CHECK_EQ(TextSource::kSteps, sourceAt(1).step);  // there is no word before it
    std::vector<int> steps;
    for (Micros time = kSecond; time < 2 * kSecond; time += kSecond / 60) steps.push_back(sourceAt(time).step);
    CHECK_EQ(0, steps.front());
    CHECK_EQ(TextSource::kSteps, steps.back());
    CHECK(std::is_sorted(steps.begin(), steps.end()));
    project.clip(id)->as<timeline::TextContent>()->karaoke = timeline::Karaoke::Circled;
    CHECK_EQ(0, sourceAt(0).step);  // drawn around the first word too
    CHECK_EQ(TextSource::kSteps, sourceAt(kSecond * 9 / 10).step);
    project.clip(id)->as<timeline::TextContent>()->karaoke = timeline::Karaoke::Typing;
    CHECK_EQ(size_t{2}, sourceAt(kSecond * 4 / 10).spokenLetters);
}

TEST(a_word_fills_letter_by_letter_and_only_the_one_being_said_moves) {
    timeline::Project project;
    timeline::TextContent text{"four words", {}, timeline::Karaoke::Sweep, {{"four", 0, kSecond}, {"words", kSecond, 2 * kSecond}}};
    edit::addClip(project, text, 0, 3 * kSecond);
    const auto sourceAt = [&](Micros time) { return std::get<TextSource>(layerAt(planFrame(project, time), 0).source); };
    CHECK_EQ(size_t{2}, sourceAt(kSecond * 4 / 10).spokenLetters);
    CHECK_EQ(size_t{4}, sourceAt(kSecond * 95 / 100).spokenLetters);
    text.karaoke = timeline::Karaoke::Jump;
    timeline::Project other;
    edit::addClip(other, text, 0, 3 * kSecond);
    const std::vector<Pose> words = layerAt(planFrame(other, kSecond * 15 / 10), 0).words;
    CHECK_EQ(size_t{2}, words.size());
    CHECK(words[0].y == 0 && words[1].y < 0);
}

TEST(names_of_the_catalog_are_unique) {
    CHECK(idsAreUnique(textPresets()) && idsAreUnique(spokenWays()));
    CHECK(idsAreUnique(effects()) && idsAreUnique(transitions()) && idsAreUnique(filters()));
    CHECK(idsAreUnique(entrances()) && idsAreUnique(loops()) && idsAreUnique(shapes()) && idsAreUnique(patterns()) && idsAreUnique(warps()) && idsAreUnique(palettes()) && idsAreUnique(backdropPresets()) && idsAreUnique(fonts()));
    CHECK(findEffect("no such effect") == nullptr);
}

TEST(every_group_of_filters_has_some_and_none_is_there_twice) {
    std::vector<int> counts(filterGroups().size());
    std::set<std::string_view> labels;
    for (const FilterEntry& filter : filters()) {
        counts.at(static_cast<size_t>(filter.group))++;
        CHECK(labels.insert(filter.label).second);
    }
    CHECK(std::all_of(counts.begin(), counts.end(), [](int count) { return count >= 5; }));
}

// A color that is less than nothing or a power of zero is black or worse on some phones.
TEST(filters_have_numbers_that_can_be_drawn) {
    for (const FilterEntry& filter : filters()) {
        const Grade& grade = filter.grade;
        for (const Rgb& power : {grade.gamma, grade.gain}) CHECK(power.r > 0.4f && power.g > 0.4f && power.b > 0.4f);
        // White stays about as bright as it was, so that nothing burns out.
        for (const Rgb& made : {grade.red, grade.green, grade.blue}) CHECK(std::abs(made.r + made.g + made.b - 1) < 0.021f);
        for (const float part : {grade.curve, grade.density, grade.skin, grade.grain, grade.halo.r, grade.halo.g, grade.halo.b}) CHECK(part >= 0 && part <= 1);
        CHECK(grade.contrast > 0.5f && grade.saturation >= 0);
    }
}

TEST(ready_backdrops_use_what_there_is) {
    for (const BackdropPreset& preset : backdropPresets()) {
        const PatternEntry* pattern = findPattern(preset.pattern);
        CHECK(pattern != nullptr && (preset.warp.empty() || findWarp(preset.warp) != nullptr));
        CHECK(std::any_of(palettes().begin(), palettes().end(), [&](const PaletteEntry& palette) { return palette.id == preset.palette; }));
        const timeline::BackdropContent backdrop = makeBackdrop(preset);
        for (size_t i = 0; pattern != nullptr && i < 3; i++) CHECK(backdrop.dials[i].base() >= pattern->dials[i].from && backdrop.dials[i].base() <= pattern->dials[i].to);
    }
}

TEST(a_surprise_is_one_that_can_be_drawn_and_comes_again_with_its_number) {
    std::set<std::string> seen;
    for (uint32_t number = 0; number < 300; number++) {
        const timeline::BackdropContent backdrop = surprise(number);
        CHECK(backdrop == surprise(number));
        const PatternEntry* pattern = findPattern(backdrop.pattern);
        CHECK(pattern != nullptr && (backdrop.warp.empty() || findWarp(backdrop.warp) != nullptr));
        for (size_t i = 0; pattern != nullptr && i < 3; i++) CHECK(backdrop.dials[i].base() >= pattern->dials[i].from && backdrop.dials[i].base() <= pattern->dials[i].to);
        seen.insert(backdrop.pattern + backdrop.warp);
    }
    CHECK(seen.size() > 100);
}

TEST(a_backdrop_goes_on_where_it_was_cut) {
    timeline::Project project;
    timeline::BackdropContent backdrop = makeBackdrop("mesh");
    backdrop.speed = 2;
    backdrop.zoom.addKey({0, 1, timeline::easingNamed("linear")});
    backdrop.zoom.addKey({4 * kSecond, 3, {}});
    const timeline::ClipId left = edit::insertContentIntoMain(project, backdrop, 0, 4 * kSecond);
    const auto sourceAt = [&](Micros time) { return std::get<PatternSource>(layerAt(planFrame(project, time), 0).source); };
    const PatternSource before = sourceAt(3 * kSecond);
    CHECK_EQ(6.0f, before.seconds);
    timeline::ClipId right{};
    CHECK(edit::split(project, left, kSecond, &right).ok());
    CHECK_EQ(before.seconds, sourceAt(3 * kSecond).seconds);
    CHECK(std::fabs(before.zoom - sourceAt(3 * kSecond).zoom) < 0.02f);
}

TEST(numbers_no_shader_can_use_are_kept_away_from_it) {
    timeline::BackdropContent backdrop = makeBackdrop("mesh");
    backdrop.zoom = 0;
    backdrop.bendSize = -3;
    backdrop.dials[0] = 1e9f;
    const PatternSource source = patternAt(backdrop, 0);
    CHECK(source.zoom > 0 && source.bendSize > 0 && source.dials[0] <= findPattern("mesh")->dials[0].to);
}

TEST(every_ready_shape_can_be_drawn_all_the_time) {
    for (const ShapeEntry& entry : shapes()) {
        const timeline::ShapeContent shape = makeShape(entry.id, {200, 100, 50});
        for (const Micros time : {Micros{0}, kSecond / 3, 2 * kSecond, 20 * kSecond}) {
            const ShapeSource source = shapeAt(shape, time);
            CHECK(!source.area.empty() || !source.line.empty() || time == 0);
            CHECK(!source.copies.empty());
            for (const auto& point : source.line) CHECK(std::isfinite(point.x) && std::isfinite(point.y));
        }
    }
}

TEST(a_line_can_be_drawn_little_by_little) {
    timeline::ShapeContent shape;
    shape.stroke = 0.1f;
    const auto lengthAt = [&](float to) {
        shape.trimTo = to;
        const ShapeSource source = shapeAt(shape, 0);
        float length = 0;
        for (size_t i = 1; i < source.line.size(); i++) {
            if (!source.line[i].begins) length += std::hypot(source.line[i].x - source.line[i - 1].x, source.line[i].y - source.line[i - 1].y);
        }
        return length;
    };
    const float whole = lengthAt(1);
    CHECK(whole > 0);
    CHECK(std::fabs(lengthAt(0.5f) - whole / 2) < whole * 0.02f);
    CHECK_EQ(0.0f, lengthAt(0));
}

TEST(copies_of_a_shape_follow_each_other) {
    timeline::ShapeContent shape;
    CHECK(shapeAt(shape, 0).isSingle());
    shape.copies = 4;
    shape.stepX = 0.1f;
    shape.stepOpacity = 0.5f;
    const ShapeSource source = shapeAt(shape, 0);
    CHECK_EQ(size_t{4}, source.copies.size());
    CHECK(std::fabs(source.copies[1].x - source.copies[0].x - 0.1f) < 0.001f);
    CHECK(source.copies[3].opacity < source.copies[2].opacity);
}

TEST(words_and_letters_move_on_their_own) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{"one two", {}, {}, {}}, 0, 4 * kSecond);
    timeline::Motion& motion = project.clip(id)->look.motion;
    motion.inTime = kSecond;
    for (const EntranceEntry& entrance : entrances()) {
        motion.in = entrance.id;
        const Layer coming = layerAt(planFrame(project, kSecond / 4), 0), there = layerAt(planFrame(project, 2 * kSecond), 0);
        CHECK_EQ(entrance.unit == Unit::Words ? size_t{2} : size_t{0}, coming.words.size());
        CHECK_EQ(entrance.unit == Unit::Letters, !coming.letters.empty());
        CHECK(there.words.empty() && there.letters.empty());
    }
}

TEST(ready_texts_name_what_there_is) {
    CHECK(idsAreUnique(textPresets()));
    const auto isKnown = [](const auto& entries, const std::string& id) {
        return id.empty() || std::any_of(entries.begin(), entries.end(), [&](const auto& entry) { return entry.id == id; });
    };
    for (const TextPresetEntry& preset : textPresets()) {
        timeline::Clip clip;
        clip.content = timeline::TextContent{"abc", {}, {}, {}};
        preset.apply(*clip.as<timeline::TextContent>(), clip.look.motion);
        CHECK(isKnown(fonts(), clip.as<timeline::TextContent>()->style.font));
        CHECK(isKnown(entrances(), clip.look.motion.in) && isKnown(entrances(), clip.look.motion.out) && isKnown(loops(), clip.look.motion.loop));
    }
}

TEST(scopes_show_light_and_colors) {
    Pixels red = Pixels::blank(20, 10);
    for (size_t i = 0; i < red.rgba.size(); i += 4) red.rgba[i] = 200;
    const Pixels scopes = render::scopesOf(red);
    // Not very light: its line is in the lower part of the left picture.
    const int line = scopes.height - 1 - static_cast<int>(200 * 0.2126 / 255 * (scopes.height - 1));
    CHECK(scopes.at(60, line)[0] > 200);
    CHECK(scopes.at(60, 20)[0] == 0);
    CHECK(render::scopesOf({}).width == scopes.width);
}

TEST(effects_have_settings_that_make_sense) {
    for (const EffectEntry& entry : effects()) {
        CHECK(static_cast<size_t>(entry.group) < effectGroups().size());
        const timeline::EffectUse use = makeEffect(entry.id);
        for (size_t i = 0; i < entry.dials.size(); i++) {
            const Dial& dial = entry.dials[i];
            if (dial.label.empty()) continue;
            CHECK(dial.from < dial.to && dial.start >= dial.from && dial.start <= dial.to);
            CHECK_EQ(dial.start, use.dials[i].at(0));
        }
    }
}

TEST(transitions_are_found_in_their_groups) {
    std::vector<int> found(transitionGroups().size());
    for (const TransitionEntry& entry : transitions()) {
        CHECK(static_cast<size_t>(entry.group) < found.size());
        found[static_cast<size_t>(entry.group)]++;
        CHECK(findTransition(entry.id) == &entry);
    }
    CHECK(std::all_of(found.begin(), found.end(), [](int count) { return count > 0; }));
    CHECK(std::is_sorted(transitions().begin(), transitions().end(), [](const TransitionEntry& a, const TransitionEntry& b) { return a.group < b.group; }));
}

TEST(effects_hit_with_the_marks_with_points_or_by_speed) {
    samples::ThreeClips s;
    timeline::EffectUse use = makeEffect("hit-bloom");
    CHECK(use.timing.by == timeline::Rhythm::Marks && makeEffect("blur").timing.by == timeline::Rhythm::Always);
    use.amount = 1.0f;
    const auto now = [&](Micros time) {
        s.project.clip(s.b)->look.effects = {use};
        const FramePlan plan = planFrame(s.project, time);
        return layerAt(plan, 0).effects.at(0);
    };
    const Micros start = s.project.clip(s.b)->start;
    CHECK_EQ(1.0f, now(start).amount);  // without marks by speed: two in a second
    CHECK(now(start + kSecond * 4 / 10).amount < 0.02f && now(start + kSecond / 2).amount > 0.99f);
    // Marks are times of the movie, not of the clip.
    s.project.markers = {start + kSecond, start + 2 * kSecond, start + 3 * kSecond};
    CHECK_EQ(0.0f, now(start + kSecond / 2).amount);
    CHECK(now(start + kSecond).amount == 1 && now(start + kSecond).since == 0 && now(start + 2 * kSecond).count == 1);
    use.timing.every = 2;
    CHECK(now(start + 2 * kSecond).amount < 0.01f && now(start + 3 * kSecond).amount == 1);
    use.timing.shift = -0.5f;
    CHECK_EQ(1.0f, now(start + 5 * kSecond / 2).amount);
    // Points are times of the clip.
    use.timing = {.by = timeline::Rhythm::Points, .points = {kSecond / 4}};
    CHECK(now(start).amount == 0 && now(start + kSecond / 4).amount == 1);
    use.timing = {};
    CHECK(now(start).amount == 1 && now(start).since < 0);
}

TEST(inside_of_a_group_effects_hit_with_the_marks_of_the_movie) {
    timeline::Project project;
    const auto text = edit::addClip(project, timeline::TextContent{"a", {}, {}, {}}, 2 * kSecond, 4 * kSecond);
    timeline::EffectUse use = makeEffect("hit-flash");
    use.amount = 1.0f;
    project.clip(text)->look.effects = {use};
    project.markers = {3 * kSecond};
    timeline::ClipId group = timeline::ClipId::None;
    CHECK(edit::makeGroup(project, {text}, "Group", &group).ok());
    const auto strength = [&](Micros time) {
        const FramePlan plan = planFrame(project, time);
        for (const Step& step : plan.steps) {
            if (const auto* draw = std::get_if<DrawLayer>(&step)) {
                if (const auto* inside = std::get_if<GroupSource>(&draw->layer.source)) return layerAt(*inside->plan, 0).effects.at(0).amount;
            }
        }
        return -1.0f;
    };
    CHECK_EQ(0.0f, strength(5 * kSecond / 2));
    CHECK_EQ(1.0f, strength(3 * kSecond));
}

TEST(there_are_effects_for_the_beat_for_edits_and_glitches) {
    const auto count = [](EffectGroup group) { return std::count_if(effects().begin(), effects().end(), [group](const EffectEntry& entry) { return entry.group == group; }); };
    CHECK(count(EffectGroup::Beat) + count(EffectGroup::Aura) >= 25);
    CHECK(count(EffectGroup::Glitch) >= 28);
    CHECK_EQ(static_cast<size_t>(EffectGroup::Opacity) + 1, effectGroups().size());
}

TEST(effects_lie_one_over_the_other_for_their_stretch) {
    samples::ThreeClips s;
    timeline::EffectUse first = makeEffect("bloom"), second = makeEffect("mirror"), off = makeEffect("glitch");
    second.from = kSecond;
    second.to = 2 * kSecond;
    off.on = false;
    s.project.clip(s.a)->look.effects = {first, second, off};
    CHECK_EQ(size_t{1}, layerAt(planFrame(s.project, 0), 0).effects.size());
    CHECK_EQ(size_t{2}, layerAt(planFrame(s.project, 3 * kSecond / 2), 0).effects.size());
    CHECK_EQ(size_t{1}, layerAt(planFrame(s.project, 3 * kSecond), 0).effects.size());
}

namespace {

timeline::ClipId addCamera(timeline::Project& project, const timeline::CameraContent& camera) { return edit::addClip(project, camera, 0, 30 * kSecond); }

std::vector<timeline::ClipId> orderOf(const FramePlan& plan) {
    std::vector<timeline::ClipId> order;
    for (const Step& step : plan.steps) {
        if (const auto* draw = std::get_if<DrawLayer>(&step)) order.push_back(draw->layer.clip);
    }
    return order;
}

}  // namespace

TEST(a_camera_that_stands_still_changes_nothing) {
    samples::ThreeClips s;
    const timeline::ClipId star = edit::addClip(s.project, makeShape("star", {}), 0, kSecond);
    timeline::Transform& at = s.project.clip(star)->look.transform;
    at.x = 0.2f;
    at.y = -0.1f;
    CHECK(!layerAt(planFrame(s.project, 0), 1).placement);  // without depth, nobody asks for it
    addCamera(s.project, {});
    const Layer seen = layerAt(planFrame(s.project, 0), 1);
    CHECK(seen.placement && std::fabs(seen.placement->x - 0.2f) < 0.001f && std::fabs(seen.placement->y + 0.1f) < 0.001f);
    CHECK(seen.placement && std::fabs(seen.placement->closeness - 1) < 0.001f);
}

TEST(the_camera_goes_forward_zooms_and_orbits) {
    timeline::CameraContent camera;
    camera.z = 0.75f;
    CHECK(std::fabs(placementOf(viewAt(camera, 0), 0, 0, 0, 0, 0, 0, true).closeness - 2) < 0.001f);
    CHECK(placementOf(viewAt(camera, 0), 0, 0, -2, 0, 0, 0, true).closeness == 0);  // behind it
    camera.z = 0;
    camera.lens = 2;
    CHECK(std::fabs(placementOf(viewAt(camera, 0), 0.1f, 0, 0, 0, 0, 0, true).x - 0.2f) < 0.001f);
    camera.lens = 1;
    camera.orbitY = 90;
    // From the right side, what was far away is on the right, and what was on the right is near.
    CHECK(placementOf(viewAt(camera, 0), 0, 0, 0.5f, 0, 0, 0, true).x > 0.2f);
    CHECK(placementOf(viewAt(camera, 0), 0.5f, 0, 0, 0, 0, 0, true).closeness > 1.2f);
    camera.orbitY = 0;
    camera.orbitX = 90;  // from above
    CHECK(placementOf(viewAt(camera, 0), 0, -0.5f, 0, 0, 0, 0, true).closeness > 1.2f);
}

TEST(what_is_near_lies_over_what_is_far) {
    samples::ThreeClips s;
    const auto add = [&](float x, float z, bool isBody) {
        const timeline::ClipId id = isBody ? edit::addClip(s.project, timeline::ModelContent{}, 0, 5 * kSecond) : edit::addClip(s.project, makeShape("star", {}), 0, 5 * kSecond);
        s.project.clip(id)->look.transform.x = x;
        s.project.clip(id)->look.transform.z = z;
        return id;
    };
    const auto near = add(-0.4f, -0.3f, true), far = add(0.4f, 1, false), same = add(0.4f, 0, false);
    timeline::CameraContent camera;
    for (const float around : {-60.0f, 0.0f, 60.0f}) {
        camera.orbitY = around;
        const timeline::ClipId id = addCamera(s.project, camera);
        const std::vector<timeline::ClipId> order = orderOf(planFrame(s.project, 0));
        // On one plane with the video, the star stays over it, from wherever one looks.
        CHECK((order == std::vector{far, s.a, same, near} || order == std::vector{far, s.a, near, same}));
        edit::remove(s.project, id);
    }
    camera.orbitY = 180;
    addCamera(s.project, camera);
    CHECK(orderOf(planFrame(s.project, 0)).front() == near && orderOf(planFrame(s.project, 0)).back() == far);
}

TEST(captions_and_what_stays_on_the_screen_are_not_seen_by_the_camera) {
    samples::ThreeClips s;
    const timeline::ClipId logo = edit::addClip(s.project, makeShape("star", {}), 0, kSecond);
    s.project.clip(logo)->look.transform.onScreen = true;
    timeline::CameraContent camera;
    camera.z = 1;
    addCamera(s.project, camera);
    const FramePlan plan = planFrame(s.project, 0);
    CHECK(layerAt(plan, 0).placement.has_value());
    CHECK(!layerAt(plan, 1).placement.has_value());
}

TEST(what_is_out_of_focus_gets_soft) {
    samples::ThreeClips s;
    timeline::CameraContent camera;
    camera.soften = 1;
    addCamera(s.project, camera);
    CHECK(layerAt(planFrame(s.project, 0), 0).blur < 0.001f);
    s.project.clip(s.a)->look.transform.z = 1.5f;
    CHECK(layerAt(planFrame(s.project, 0), 0).blur > 0.5f);
}

namespace {

bool near(const Vector& a, const Vector& b) { return std::fabs(a[0] - b[0]) < 0.002f && std::fabs(a[1] - b[1]) < 0.002f && std::fabs(a[2] - b[2]) < 0.002f; }

}  // namespace

TEST(the_camera_flies_along_its_own_directions_and_looks_from_where_it_is) {
    timeline::CameraContent camera;
    CHECK(near(viewAt(camera, 0).eye(), {0, 0, -kEye}));
    camera.lookY = 90;  // to the right
    const View right = viewAt(camera, 0);
    CHECK(near(right.eye(), {0, 0, -kEye}));  // turning does not move it
    CHECK(near(right.matrix.undone({0, 0, 1}), {1, 0, 0}));
    CHECK(placementOf(right, 2, 0, -kEye, 0, 0, 0, true).closeness > 0);
    camera.lookY = 0;
    camera.lookX = 60;
    CHECK(viewAt(camera, 0).matrix.undone({0, 0, 1})[1] < -0.8f);  // up
    camera.depth = 1;
    camera.x = -0.5f;
    CHECK(near(viewAt(camera, 0).eye(), {-0.5f, 0, 1 - kEye}));
}

TEST(the_camera_aims_and_layers_face_it_from_anywhere) {
    timeline::CameraContent camera;
    camera.x = 0.4f;
    camera.y = -0.3f;
    camera.depth = 0.7f;
    camera.orbitX = 25;
    camera.orbitY = -130;
    camera.roll = 15;
    const Vector place{-0.8f, 0.5f, 1.2f};
    const Aim aim = aimAt(camera, 0, place);
    camera.lookX = aim.up;
    camera.lookY = aim.aside;
    const View view = viewAt(camera, 0);
    const Vector seen = view.matrix.place(place);
    CHECK(std::fabs(seen[0]) < 0.002f && std::fabs(seen[1]) < 0.002f && seen[2] > 0);
    const Turned turned = facing(view);
    CHECK(std::fabs(placementOf({}, 0, 0, 0, 40, 20, -30, true).rotation() - 40) < 0.01f);  // the tilts do not count
    const Placement straight = placementOf(view, place[0], place[1], place[2], turned.rotation, turned.tiltX, turned.tiltY, true);
    CHECK(near(straight.body.direction({1, 0, 0}), {1, 0, 0}) && near(straight.body.direction({0, 1, 0}), {0, 1, 0}));
}

TEST(a_scene_has_the_camera_and_the_layers_that_stand_in_it) {
    samples::ThreeClips s;
    const timeline::ClipId star = edit::addClip(s.project, makeShape("star", {}), 0, kSecond), logo = edit::addClip(s.project, makeShape("star", {}), 0, kSecond);
    s.project.clip(star)->look.transform.z = 2;
    s.project.clip(logo)->look.transform.onScreen = true;
    CHECK(sceneAt(s.project, 0).camera == timeline::ClipId::None);
    const timeline::ClipId camera = addCamera(s.project, {});
    const Scene scene = sceneAt(s.project, 0);
    CHECK(scene.camera == camera);
    CHECK_EQ(size_t{2}, scene.stands.size());
    CHECK(scene.stands.size() == 2 && scene.stands[1].clip == star && near(scene.stands[1].body.place({}), {0, 0, 2}));
}

TEST(a_green_screen_is_looked_at_without_the_rest) {
    samples::ThreeClips s;
    s.project.canvas.blur = 0.5f;
    CHECK(layerAt(planFrame(s.project, 0), 0).backdrop > 0);
    timeline::Look& look = s.project.clip(s.a)->look;
    look.chroma.on = true;
    look.filter.id = "noir";
    look.transform.opacity = 0.3f;
    edit::addClip(s.project, timeline::TextContent{.text = "Over it"}, 0, kSecond);
    const FramePlan plan = planFrame(s.project, 0);
    CHECK_EQ(0.0f, layerAt(plan, 0).backdrop);  // the wall would come back in it
    CHECK_EQ(size_t{2}, plan.steps.size());
    CHECK_EQ(size_t{2}, inspected(plan, {}).steps.size());

    const FramePlan matte = inspected(plan, {s.a, Inspection::Kind::Matte}), source = inspected(plan, {s.a, Inspection::Kind::Source});
    CHECK_EQ(size_t{1}, matte.steps.size());
    CHECK(layerAt(matte, 0).showsMatte && layerAt(matte, 0).chroma.on && layerAt(matte, 0).opacity == 1);
    CHECK(!layerAt(source, 0).showsMatte && !layerAt(source, 0).chroma.on && layerAt(source, 0).filter.id.empty());
    CHECK_EQ(size_t{2}, inspected(plan, {s.c, Inspection::Kind::Source}).steps.size());  // not to be seen now

    edit::setTransition(s.project, s.a, "dissolve", kSecond);
    CHECK(layerAt(inspected(planFrame(s.project, 10 * kSecond), {s.b, Inspection::Kind::Source}), 0).clip == s.b);
}

TEST(a_free_mask_changes_its_form_from_key_to_key) {
    samples::ThreeClips s;
    timeline::Clip& clip = *s.project.clip(s.a);
    clip.look.mask.shape = timeline::MaskShape::Rectangle;
    edit::freeMask(clip.look.mask);
    timeline::Path& path = clip.look.mask.path;
    edit::setKey(path, 0, true);
    edit::setKey(path, 2 * kSecond, true);
    edit::moveNodes(path, {{0, 0}}, 2 * kSecond, {-1, 0});
    const auto cornerAt = [&](Micros time) { return layerAt(planFrame(s.project, time), 0).maskArea.front().x; };
    CHECK(std::fabs(cornerAt(0) + 1.2f) < 0.001f && std::fabs(cornerAt(kSecond) + 1.7f) < 0.001f && std::fabs(cornerAt(2 * kSecond) + 2.2f) < 0.001f);
    // Cut in two, both parts go on with it.
    timeline::ClipId right{};
    CHECK(edit::split(s.project, s.a, kSecond, &right).ok());
    CHECK(std::fabs(cornerAt(kSecond) + 1.7f) < 0.001f);
    CHECK_EQ(size_t{2}, edit::keyTimes(s.project.clip(right)->look.mask.path).size());
    // Without an area there is nothing to hide the picture with.
    s.project.clip(s.a)->look.mask.path.clear();
    CHECK(layerAt(planFrame(s.project, 0), 0).mask.shape == timeline::MaskShape::None);
}

TEST(only_what_moves_is_smeared) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{.text = "Hello"}, 0, 5 * kSecond);
    timeline::Clip& clip = *project.clip(id);
    clip.look.transform.x.addKey({kSecond, -0.2f, timeline::easingNamed("linear")});
    clip.look.transform.x.addKey({2 * kSecond, 0.8f});
    const auto smearAt = [&](Micros time) { return layerAt(planFrame(project, time), 0).smear; };
    CHECK(smearAt(kSecond * 3 / 2).empty());  // nobody asked for it
    clip.look.motion.blur = 0.5f;
    CHECK(smearAt(kSecond / 2).empty() && smearAt(4 * kSecond).empty());
    const std::vector<Stance> smear = smearAt(kSecond * 3 / 2);
    CHECK(smear.size() >= 3);
    // A thirtieth of a second at one canvas height in a second, with the place it is at in the middle.
    CHECK(smear.back().x - smear.front().x < 1.0f / 30 && smear.back().x - smear.front().x > 0.02f);
    CHECK(std::fabs((smear.front().x + smear.back().x) / 2 - 0.3f) < 0.001f);
}

TEST(letters_smear_on_their_own_and_a_camera_smears_what_it_passes) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{.text = "Hello"}, 0, 5 * kSecond);
    project.clip(id)->look.motion.blur = 1;
    const auto found = std::find_if(entrances().begin(), entrances().end(), [](const EntranceEntry& entry) {
        Pose pose;
        entry.pose(0.5f, {}, pose);
        return entry.unit == Unit::Letters && std::fabs(pose.y) > 0.3f;
    });
    CHECK(found != entrances().end());
    project.clip(id)->look.motion.in = found->id;
    const Layer coming = layerAt(planFrame(project, kSecond / 10), 0);
    CHECK(coming.smear.size() >= 3 && coming.smear.front().letters.size() == 5 && !(coming.smear.front().letters == coming.smear.back().letters));

    const auto camera = edit::addClip(project, timeline::CameraContent{}, kSecond, 4 * kSecond);
    auto& eye = *project.clip(camera)->as<timeline::CameraContent>();
    eye.x.addKey({0, 0});
    eye.x.addKey({kSecond, 2});
    CHECK(!layerAt(planFrame(project, kSecond * 3 / 2), 0).smear.empty());
    CHECK(layerAt(planFrame(project, 4 * kSecond), 0).smear.empty());
}

TEST(only_a_smooth_video_that_is_slow_there_gets_pictures_in_between) {
    samples::ThreeClips s;
    edit::setSpeedCurve(s.project, s.a, {{0, 0.5}, {4 * kSecond, 0.5}, {6 * kSecond, 2}});
    const auto isBetween = [&](Micros time) { return neededFrames(planFrame(s.project, time)).front().source.between; };
    CHECK(!isBetween(kSecond));
    s.project.clip(s.a)->as<timeline::MediaContent>()->smooth = true;
    CHECK(isBetween(kSecond));
    CHECK(!isBetween(s.project.clip(s.a)->end() - kSecond));
    CHECK(edit::freezeFrame(s.project, s.a, kSecond, kSecond).ok());
    CHECK(!isBetween(kSecond * 3 / 2));
}

TEST(a_layer_is_seen_back_from_where_it_is_drawn) {
    const timeline::Slant slant{0.3f, -0.2f};
    const Matrix toScreen = onCanvas(0.2f, -0.1f, 25, 30, -50, 1.6f) * slanted(slant);
    const Sight sight = sightOf(toScreen);
    for (const Vector& place : {Vector{0, 0, 0}, Vector{0.3f, -0.2f, 0.1f}, Vector{-0.4f, 0.25f, -0.2f}}) {
        const auto on = [&](size_t row) { return toScreen.numbers[row] * place[0] + toScreen.numbers[4 + row] * place[1] + toScreen.numbers[8 + row] * place[2] + toScreen.numbers[12 + row]; };
        const float far = on(3), across = on(0) / far, down = on(1) / far;
        for (size_t i = 0; i < 3; i++) CHECK(std::fabs(sight.eye[i] + (sight.ahead[i] + across * sight.across[i] + down * sight.down[i]) * far - place[i]) < 0.001f);
    }
    CHECK(sightOf(onCanvas(0, 0, 0, 0, 0, 1)).eye[2] < 0);  // it is seen from in front
    CHECK(sightOf(onCanvas(0, 0, 0, 0, 180, 1)).eye[2] > 0);
    const Sight nowhere = sightOf(onCanvas(0, 0, 0, 90, 90, 1));
    CHECK(std::isfinite(nowhere.eye[0]) && std::isfinite(nowhere.ahead[2]));
}

TEST(thickness_moves_with_keyframes_and_bodies_have_their_own) {
    timeline::Project project;
    const auto id = edit::addClip(project, timeline::TextContent{.text = "Hello"}, 0, 4 * kSecond);
    CHECK(timeline::isFlat(layerAt(planFrame(project, kSecond), 0).solid));
    auto& solid = project.clip(id)->look.solid;
    solid.depth.addKey({0, 0});
    solid.depth.addKey({2 * kSecond, 0.4f});
    CHECK(std::fabs(layerAt(planFrame(project, kSecond), 0).solid.depth - 0.2f) < 0.01f);
    solid = {.back = timeline::SolidBack::Readable};
    CHECK(!timeline::isFlat(layerAt(planFrame(project, kSecond), 0).solid));
    timeline::Clip body;
    body.content = timeline::ModelContent{};
    CHECK(timeline::property("solid-depth").of(body) == nullptr);
}
