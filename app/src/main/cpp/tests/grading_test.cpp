#include <cmath>

#include "check.h"
#include "edit/operations.h"
#include "edit/toning.h"
#include "fakes.h"
#include "media/lut.h"
#include "render/frame_plan.h"
#include "samples.h"
#include "storage/project_json.h"
#include "storage/project_package.h"
#include "studio/importer.h"
#include "timeline/properties.h"

using namespace kortavo;
using timeline::ToneCurve;

namespace {

bool isNear(float a, float b) { return std::fabs(a - b) < 0.001f; }

// A cube in which every color stays, but for `title` and what comes before it.
std::string cube(const std::string& before = "") {
    std::string text = before + "TITLE \"Same\"\r\n# made by hand\r\nLUT_3D_SIZE 2\r\n\r\n";
    for (const char* line : {"0 0 0", "1 0 0", "0 1 0", "1 1 0", "0 0 1", "1 0 1", "0 1 1", "1 1 1"}) text += std::string(line) + "\r\n";
    return text;
}

timeline::AssetId addLut(timeline::Project& project, const std::string& path = "look.cube") {
    return edit::addAsset(project, {.kind = timeline::AssetKind::Lut, .path = path, .name = "look.cube"});
}

}  // namespace

TEST(a_curve_goes_through_its_points_and_never_over_them) {
    CHECK(isNear(0.3f, timeline::toneAt({}, 0.3f)));
    CHECK(isNear(0.3f, timeline::toneAt({{0, 0}, {1, 1}}, 0.3f)));
    const ToneCurve curve{{0.1f, 0.2f}, {0.4f, 0.8f}, {0.5f, 0.8f}, {0.9f, 0.3f}};
    for (const timeline::TonePoint& point : curve) CHECK(isNear(point.y, timeline::toneAt(curve, point.x)));
    CHECK(isNear(0.2f, timeline::toneAt(curve, 0)) && isNear(0.3f, timeline::toneAt(curve, 1)));
    float before = 0;
    for (int i = 0; i <= 100; i++) {
        const float x = static_cast<float>(i) / 100, y = timeline::toneAt(curve, x);
        CHECK(y >= 0.199f && y <= 0.801f);
        if (x <= 0.4f) CHECK(y >= before - 0.0001f);
        before = y;
    }
}

TEST(points_of_a_curve_stay_in_order) {
    ToneCurve curve;
    CHECK_EQ(size_t{1}, edit::addTonePoint(curve, {0.5f, 0.7f}));
    CHECK_EQ(size_t{3}, curve.size());
    CHECK_EQ(size_t{1}, edit::addTonePoint(curve, {0.501f, 0.2f}));  // it is there already
    edit::moveTonePoint(curve, 1, {2, 2});
    CHECK(curve[1].x < curve[2].x && curve[1].y == 1);
    edit::moveTonePoint(curve, 0, {0.2f, 0});
    CHECK(isNear(0.2f, curve[0].x));  // ends move too: that is what makes black blacker
    edit::moveTonePoint(curve, 0, {0, 0});
    edit::removeTonePoint(curve, 0);
    CHECK(!edit::canRemoveTonePoint(curve, 2) && !edit::canRemoveTonePoint(curve, static_cast<size_t>(-1)) && !edit::canRemoveTonePoint({}, 1));
    CHECK_EQ(size_t{3}, curve.size());
    edit::removeTonePoint(curve, 1);
    CHECK(curve.empty());
    for (int i = 0; i < 40; i++) (void)edit::addTonePoint(curve, {static_cast<float>(i) / 40, 0.5f});
    CHECK(curve.size() <= timeline::kMostTonePoints);
}

TEST(a_hue_between_two_gets_some_of_both) {
    timeline::Grading grading;
    grading.hues[0].saturation = 1;  // red
    CHECK(isNear(1, timeline::shiftAt(grading, 0).saturation) && isNear(1, timeline::shiftAt(grading, 360).saturation));
    CHECK(isNear(0.5f, timeline::shiftAt(grading, 15).saturation));
    CHECK(isNear(0, timeline::shiftAt(grading, 30).saturation) && isNear(0, timeline::shiftAt(grading, 200).saturation));
    CHECK(timeline::shiftAt(grading, 340).saturation > 0.3f);
}

TEST(a_cube_file_is_read) {
    media::Lut lut;
    CHECK(media::readCube(cube("\xEF\xBB\xBF"), lut).ok());
    CHECK_EQ(2, lut.size);
    CHECK((lut.colorAt(1, 0, 0) == std::array<float, 3>{1, 0, 0}) && (lut.colorAt(0, 1, 1) == std::array<float, 3>{0, 1, 1}));
    CHECK(media::readCube(cube("DOMAIN_MIN -1 0 0\nDOMAIN_MAX 2 1 1\nSOMETHING else\n"), lut).ok());
    CHECK(lut.from[0] == -1 && lut.to[0] == 2);
    // Only curves: red is turned around.
    CHECK(media::readCube("LUT_1D_SIZE 3\n1 0 0\n0.5 0.5 0.5\n0 1 1\n", lut).ok());
    const auto color = lut.colorAt(0, lut.size - 1, lut.size / 2);
    CHECK(isNear(1, color[0]) && isNear(1, color[1]) && isNear(0.5f, color[2]));
}

TEST(what_is_no_cube_file_is_refused) {
    const std::string whole = cube();
    media::Lut lut;
    lut.size = 7;
    for (const std::string& text : {std::string(), std::string("hello"), std::string("0 0 0\n"), whole.substr(0, whole.size() - 8), whole + "1 1 1\n", whole + "1 x 1\n", std::string("LUT_3D_SIZE 1\n0 0 0\n"),
                                    std::string("LUT_3D_SIZE 999999\n0 0 0\n"), std::string("LUT_3D_SIZE nan\n0 0 0\n"), cube("DOMAIN_MIN 1 1 1\n"), cube("LUT_1D_SIZE 2\n"),
                                    cube("LUT_3D_INPUT_RANGE nan 1\n"), cube("LUT_3D_INPUT_RANGE 0 inf\n")}) {
        CHECK(!media::readCube(text, lut).ok());
    }
    CHECK_EQ(7, lut.size);
}

TEST(colors_and_their_lut_are_saved_and_travel) {
    fakes::TempFolder temp;
    storage::ProjectStore here((temp.path / "here").string()), there((temp.path / "there").string());
    samples::ThreeClips s;
    std::string id;
    CHECK(here.create(s.project, id).ok());
    const std::string file = here.mediaFolder(id) + "/look.cube", unused = here.mediaFolder(id) + "/other.cube";
    CHECK(files::write(file, cube()).ok() && files::write(unused, cube()).ok());
    timeline::GradingOf<timeline::Animated>& grading = s.project.clip(s.a)->look.grading;
    grading.lut = addLut(s.project, file);
    addLut(s.project, unused);
    grading.lutAmount.addKey({0, 0.25f});
    grading.curves[2] = {{0, 0.125f}, {0.5f, 0.75f}, {1, 1}};
    grading.hues[7].hue = -0.5f;
    grading.hues[3].lightness.addKey({kSecond, 0.5f});
    timeline::Project read;
    CHECK(storage::fromJson(storage::toJson(s.project), read).ok());
    CHECK(read == s.project);

    here.removeUnusedMedia(id, s.project);
    CHECK(files::exists(file) && !files::exists(unused));
    CHECK(here.save(id, s.project).ok());
    Progress progress;
    std::string arrived;
    const std::string package = (temp.path / "p.kortavo").string();
    storage::UserFonts fonts((temp.path / "fonts").string());
    CHECK(storage::packProject(here, fonts, id, package, progress).ok() && storage::unpackProject(there, fonts, package, progress, arrived).ok());
    CHECK(there.load(arrived, read).ok());
    const timeline::Asset* lut = read.asset(read.clip(s.a)->look.grading.lut);
    CHECK(lut != nullptr && files::exists(lut->path));
}

TEST(strange_colors_in_a_project_are_repaired) {
    samples::ThreeClips s;
    timeline::GradingOf<timeline::Animated>& grading = s.project.clip(s.a)->look.grading;
    grading.lut = s.project.assets.front().id;  // a video
    grading.curves[0] = {{0.9f, 7}, {0.1f, -3}, {0.1f, 0.5f}};
    grading.curves[1] = {{0.5f, 0.5f}};
    const timeline::AssetId lut = addLut(s.project);
    s.project.clip(s.b)->content = timeline::MediaContent{.asset = lut};
    timeline::Project read;
    CHECK(storage::fromJson(storage::toJson(s.project), read).ok());
    const timeline::GradingOf<timeline::Animated>& repaired = read.clip(s.a)->look.grading;
    CHECK(repaired.lut == timeline::AssetId::None && repaired.curves[1].empty());
    CHECK((repaired.curves[0] == ToneCurve{{0.1f, 0}, {0.9f, 1}}));
    CHECK(read.clip(s.b) == nullptr);  // a LUT is nothing to look at
}

TEST(a_frame_names_the_luts_it_needs) {
    samples::ThreeClips s;
    const timeline::AssetId first = addLut(s.project), second = addLut(s.project);
    s.project.clip(s.a)->look.grading.lut = first;
    const timeline::ClipId effect = edit::addClip(s.project, timeline::EffectContent{}, 0, kSecond);
    s.project.clip(effect)->look.grading.lut = second;
    timeline::hueShift(3, 1).of(*s.project.clip(effect))->addKey({0, -1});
    timeline::hueShift(3, 1).of(*s.project.clip(effect))->addKey({kSecond, 1});
    const render::FramePlan plan = render::planFrame(s.project, kSecond / 2);
    CHECK((render::neededLuts(plan) == std::vector{second, first}));
    CHECK(isNear(0, std::get<render::ApplyEffect>(plan.steps.back()).grading.hues[3].saturation));
    CHECK(render::neededLuts(render::inspected(plan, {s.a, render::Inspection::Kind::Source})).empty());
}

TEST(only_hues_that_change_something_are_among_the_keyframes) {
    timeline::Clip clip;
    CHECK(!timeline::hueShift(5, 0).fits(clip));
    clip.look.grading.hues[5].hue = 0.2f;
    CHECK(timeline::hueShift(5, 0).fits(clip) && !timeline::hueShift(5, 1).fits(clip));
    CHECK_EQ(std::string_view("hue-6-turn"), timeline::hueShift(5, 0).id);
}

TEST(a_lut_is_opened_for_the_selected_clip) {
    fakes::Device device;
    studio::Tools tools = device.tools();
    samples::ThreeClips s;
    std::string id;
    CHECK(device.store.create(s.project, id).ok());
    studio::Session session(tools, id, s.project);
    studio::Worker worker([] {});
    session.select(s.a);
    const auto open = [&](const std::string& contents) {
        studio::importFiles(session, worker, {{contents, "Teal.cube"}}, studio::ImportAs::Lut);
        fakes::finish(worker);
    };
    open("not a table");
    CHECK(session.takeMessage().find("not a .cube file") != std::string::npos);
    CHECK(session.selected()->look.grading.lut == timeline::AssetId::None);
    open(cube());
    const timeline::Asset* lut = session.project().asset(session.selected()->look.grading.lut);
    CHECK(lut != nullptr && lut->kind == timeline::AssetKind::Lut && lut->name == "Teal.cube");
    CHECK(session.selection() == s.a);
}
