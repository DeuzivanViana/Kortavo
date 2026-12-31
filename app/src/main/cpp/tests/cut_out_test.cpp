#include <cmath>
#include <filesystem>
#include <numeric>

#include "base/files.h"
#include "check.h"
#include "edit/operations.h"
#include "fakes.h"
#include "media/matte_file.h"
#include "render/frame_plan.h"
#include "samples.h"
#include "storage/project_copy.h"
#include "storage/project_package.h"
#include "studio/cutting_out.h"
#include "vision/person_net.h"

using namespace kortavo;
using timeline::Cutout;

namespace {

// Somebody in a red shirt, drawn with a few ellipses.
Pixels portrait() {
    Pixels picture = Pixels::blank(96, 128);
    const auto put = [&](auto&& covers, uint8_t r, uint8_t g, uint8_t b) {
        for (int y = 0; y < picture.height; y++) {
            for (int x = 0; x < picture.width; x++) {
                if (!covers(static_cast<float>(x), static_cast<float>(y))) continue;
                uint8_t* pixel = picture.at(x, y);
                pixel[0] = r, pixel[1] = g, pixel[2] = b;
            }
        }
    };
    const auto ellipse = [](float middleX, float middleY, float wide, float high) {
        return [=](float x, float y) { return std::pow((x - middleX) / wide, 2.0f) + std::pow((y - middleY) / high, 2.0f) < 1; };
    };
    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < picture.width; x++) {
            uint8_t* pixel = picture.at(x, y);
            pixel[0] = static_cast<uint8_t>(60 + x / 2), pixel[1] = static_cast<uint8_t>(90 + y / 2), pixel[2] = static_cast<uint8_t>(110 + (2 * x + y) / 4), pixel[3] = 255;
        }
    }
    put(ellipse(48, 128, 34, 50), 180, 30, 40);
    put([](float x, float y) { return std::abs(x - 48) < 8 && y > 60 && y < 85; }, 200, 150, 125);
    put(ellipse(48, 46, 16, 21), 220, 170, 145);
    put([&](float x, float y) { return y < 34 && ellipse(48, 38, 18, 20)(x, y); }, 50, 35, 25);
    for (const float eye : {41.0f, 55.0f}) put(ellipse(eye, 45, 3, 1.7320508f), 40, 30, 30);
    put([](float x, float y) { return std::abs(x - 48) < 6 && std::abs(y - 57) < 1.5f; }, 150, 60, 60);
    return picture;
}

double meanOf(const std::vector<uint8_t>& matte) { return std::accumulate(matte.begin(), matte.end(), 0.0) / static_cast<double>(matte.size()); }

const render::Layer& firstLayer(const render::FramePlan& plan) { return std::get<render::DrawLayer>(plan.steps.front()).layer; }

}  // namespace

TEST(a_person_is_found_and_a_wall_is_not_one) {
    vision::PersonNet net(vision::ownPersonModel());
    CHECK(net.isReady());
    if (!net.isReady()) return;
    const Pixels person = portrait();
    // What the original model makes of the same two pictures, in ONNX Runtime.
    for (const double expected : {86.03, 86.10}) {
        const std::vector<uint8_t> matte = net.next(person);
        CHECK(std::abs(meanOf(matte) - expected) < 0.1);
        const auto at = [&](int x, int y) { return static_cast<int>(matte[static_cast<size_t>(y * person.width + x)]); };
        CHECK(at(48, 46) > 250 && at(48, 110) > 250 && at(48, 26) > 250);
        CHECK(at(10, 20) < 5 && at(22, 90) < 5 && at(34, 60) < 5);
    }
    net.forget();
    CHECK(std::abs(meanOf(net.next(person)) - 86.03) < 0.1);
    net.forget();
    CHECK(meanOf(net.next(Pixels::blank(64, 64))) < 1);
}

TEST(a_damaged_model_finds_nobody) {
    const auto whole = vision::ownPersonModel();
    CHECK(!vision::PersonNet({}).isReady());
    CHECK(!vision::PersonNet(whole.subspan(1)).isReady());
    CHECK(!vision::PersonNet(whole.first(whole.size() - 1)).isReady());
}

TEST(mattes_come_back_from_their_file) {
    const fakes::TemporaryFolder folder;
    const std::string path = files::join(folder.path(), "a.matte");
    std::vector<uint8_t> first(300 * 200), second(first.size());
    for (size_t i = 0; i < first.size(); i++) {
        first[i] = i < 20'000 ? 0 : i < 45'000 ? 255 : static_cast<uint8_t>(4 + i % 240);
        second[i] = i % 2 == 0 ? 255 : 0;
    }
    {
        media::MatteWriter writer(path, 300, 200);
        writer.add(1000, first);
        writer.add(34'000, second);
        CHECK(writer.finish().ok());
    }
    media::MatteReader reader(path);
    CHECK(reader.isOpen());
    const media::MattePtr matte = reader.at(0);
    CHECK(matte && matte->width == 300 && matte->height == 200 && matte->alpha == first);
    CHECK(reader.at(17'000) == matte);  // the same object, for the texture made of it
    CHECK(reader.at(33'000)->alpha == second);
    CHECK(reader.at(kSecond)->alpha == second);
    CHECK(reader.at(1000)->alpha == first);

    // Whatever is cut off or changed, nothing is read that is not there.
    const std::string whole = files::read(path).value_or("");
    for (size_t length = 0; length < whole.size(); length += 97) {
        CHECK(files::write(path, std::string_view(whole).substr(0, length)).ok());
        CHECK(!media::MatteReader(path).isOpen());
    }
    for (size_t i = 0; i < whole.size(); i += 501) {
        std::string changed = whole;
        changed[i] = static_cast<char>(changed[i] ^ 0x5a);
        CHECK(files::write(path, changed).ok());
        media::MatteReader other(path);
        for (const Micros time : {Micros{0}, kSecond}) {
            const media::MattePtr read = other.at(time);
            CHECK(!read || read->alpha.size() == static_cast<size_t>(read->width * read->height));
        }
    }
    CHECK(!media::MatteReader(files::join(folder.path(), "none")).isOpen());
    CHECK(media::MatteShelf().find(files::join(folder.path(), "none"), 0) == nullptr);
}

TEST(a_cut_out_layer_knows_its_matte) {
    samples::ThreeClips s;
    s.project.canvas.blur = 0.5f;
    timeline::Clip& clip = *s.project.clip(s.a);
    clip.look.cutOut.on = true;
    clip.look.cutOut.feather = 0.25f;
    CHECK(!firstLayer(render::planFrame(s.project, 0)).matte);  // nobody has looked yet: all of it is seen
    CHECK(firstLayer(render::planFrame(s.project, 0)).backdrop > 0);

    timeline::Asset& asset = s.project.assets.front();
    asset.cutouts = {{"early.matte", 0, 3 * kSecond}, {"late.matte", 3 * kSecond, 5 * kSecond}};
    const auto pathAt = [&](Micros time) {
        const render::FramePlan plan = render::planFrame(s.project, time);
        const auto& matte = firstLayer(plan).matte;
        return matte ? matte->path : std::string();
    };
    CHECK_EQ(std::string("early.matte"), pathAt(kSecond));
    CHECK_EQ(std::string("late.matte"), pathAt(4 * kSecond));
    CHECK_EQ(std::string("late.matte"), pathAt(5 * kSecond + kSecond / 2));
    CHECK_EQ(std::string(), pathAt(8 * kSecond));
    const render::FramePlan plan = render::planFrame(s.project, kSecond);
    CHECK_EQ(0.0f, firstLayer(plan).backdrop);  // it would show what was taken away
    CHECK_EQ(0.25f, firstLayer(plan).matte->edge.feather);
    CHECK(firstLayer(render::inspected(plan, {s.a, render::Inspection::Kind::Matte})).matte.has_value());
    CHECK(!firstLayer(render::inspected(plan, {s.a, render::Inspection::Kind::Source})).matte);
}

TEST(people_are_cut_out_after_one_look_at_a_clip) {
    fakes::Device device;
    studio::Tools tools = device.tools();
    studio::Worker worker(tools.wake);
    timeline::Project project;
    const auto file = edit::addAsset(project, samples::video("video.mp4", 10 * kSecond));
    const auto clip = edit::insertIntoMain(project, file, 0);
    project.clip(clip)->duration = kSecond / 5;
    std::string id;
    CHECK(device.store.create(project, id).ok());
    studio::Session session(tools, id, project);
    session.select(clip);
    CHECK(!studio::peopleKnown(session.project(), *session.selected()));

    studio::cutPeopleOut(session, worker, engine::CutOutDetail::Fast);
    fakes::finish(worker);
    CHECK(session.selected()->look.cutOut.on);
    CHECK(studio::peopleKnown(session.project(), *session.selected()));
    const std::vector<Cutout> found = session.project().asset(file)->cutouts;
    CHECK_EQ(size_t{1}, found.size());
    CHECK(media::MatteReader(found.at(0).path).isOpen());

    // Known already: no other look. A longer clip needs one.
    const int looks = device.graphics.small;
    studio::cutPeopleOut(session, worker, engine::CutOutDetail::Fast);
    fakes::finish(worker);
    CHECK_EQ(looks, device.graphics.small.load());
    session.change([&](timeline::Project& changed) { changed.clip(clip)->duration = 5 * kSecond; });
    CHECK(!studio::peopleKnown(session.project(), *session.selected()));
    session.change([&](timeline::Project& changed) { changed.assets.front().cutouts.push_back({"more.matte", kSecond / 2, 6 * kSecond}); });
    CHECK(studio::peopleKnown(session.project(), *session.selected()));  // two of them together
}

TEST(mattes_stay_and_travel_with_their_project) {
    const fakes::TemporaryFolder folder;
    storage::ProjectStore here(files::join(folder.path(), "here")), there(files::join(folder.path(), "there"));
    timeline::Project project;
    std::string id;
    CHECK(here.create(project, id).ok());
    const std::string video = here.mediaFolder(id) + "/video.mp4", used = here.mediaFolder(id) + "/video.matte", old = here.mediaFolder(id) + "/video 2.matte";
    for (const std::string& path : {video, used, old}) CHECK(files::write(path, path).ok());
    timeline::Asset asset = samples::video(video);
    asset.cutouts = {{used, 0, kSecond}};
    edit::insertIntoMain(project, edit::addAsset(project, asset), 0);
    project.main().clips.front().look.cutOut = {.on = true, .inverted = true, .shrink = 0.5f};
    CHECK(here.save(id, project).ok());
    CHECK(files::read(files::join(std::filesystem::path(here.mediaFolder(id)).parent_path().string(), "project.json")).value_or("").find("\"media/video.matte\"") != std::string::npos);
    timeline::Project loaded;
    CHECK(here.load(id, loaded).ok());
    CHECK(loaded.assets == project.assets);
    CHECK(loaded.main().clips.front().look == project.main().clips.front().look);
    here.removeUnusedMedia(id, loaded);
    CHECK(files::exists(used) && !files::exists(old));

    const std::string package = files::join(folder.path(), "trip.kortavo");
    Progress progress;
    std::string arrived;
    storage::UserFonts fonts(files::join(folder.path(), "fonts"));
    CHECK(storage::packProject(here, fonts, id, package, progress).ok());
    CHECK(storage::unpackProject(there, fonts, package, progress, arrived).ok());
    CHECK(there.load(arrived, loaded).ok());
    CHECK_EQ(used, files::read(loaded.assets.at(0).cutouts.at(0).path).value_or(""));

    CHECK(storage::copyProject(here, id, there, "Copy", progress, arrived).ok());
    CHECK(there.load(arrived, loaded).ok());
    CHECK(loaded.assets.at(0).cutouts.at(0).path.starts_with(there.mediaFolder(arrived)));
    CHECK_EQ(used, files::read(loaded.assets.at(0).cutouts.at(0).path).value_or(""));
}
