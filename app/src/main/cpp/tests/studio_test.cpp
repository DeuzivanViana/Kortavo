#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <new>

#include "captions/caption_track.h"
#include "check.h"
#include "fakes.h"
#include "studio/leveling.h"
#include "studio/reversal.h"
#include "studio/stabilizing.h"
#include "studio/captioning.h"
#include "studio/cover.h"
#include "studio/importer.h"
#include "studio/new_project.h"
#include "media/model.h"
#include "studio/outlining.h"
#include "edit/operations.h"
#include "render/catalog.h"
#include "render/shape_source.h"
#include "studio/rhythm.h"
#include "studio/silence.h"

using namespace kortavo;
using studio::ImportAs;

namespace {

timeline::Project named(const std::string& name) {
    timeline::Project project;
    project.name = name;
    project.canvas.asFirst = true;
    return project;
}

// A project that is open.
struct Desk {
    fakes::Device device;
    studio::Tools tools;
    std::string id;
    std::unique_ptr<studio::Session> session;
    studio::Worker worker{[] {}};

    explicit Desk(captions::Transcribers transcribers = {}) : tools(device.tools(std::move(transcribers))) {
        (void)device.store.create(named("Test"), id);
        open();
    }
    void open() {
        session.reset();
        timeline::Project project;
        CHECK(device.store.load(id, project).ok());
        session = std::make_unique<studio::Session>(tools, id, std::move(project));
    }
    void import(std::vector<studio::PickedFile> chosen, ImportAs as) {
        studio::importFiles(*session, worker, std::move(chosen), as);
        fakes::finish(worker);
    }
    const timeline::Project& project() const { return session->project(); }
};

const studio::PickedFile kVideo{"content://1", "video.mp4"}, kMusic{"content://2", "music.mp3"};

class OneWord final : public captions::Transcriber {
public:
    std::string id() const override { return "one"; }
    std::string name() const override { return "One word"; }
    std::string description() const override { return ""; }
    bool writesText() const override { return true; }
    Status transcribe(const captions::Speech&, const captions::Request& request, Progress&, captions::TranscriptionWatch&, std::vector<captions::Transcript>& found) override {
        found.push_back({"pt", {{kSecond, 2 * kSecond, "olá", {}}}});
        if (request.alsoEnglish) found.push_back({"en", {{kSecond, 2 * kSecond, "hello", {}}}});
        return Status::success();
    }
};

class Listener final : public captions::Transcriber {
public:
    std::vector<float> heard;
    std::string id() const override { return "listener"; }
    std::string name() const override { return "Listener"; }
    std::string description() const override { return ""; }
    bool writesText() const override { return true; }
    Status transcribe(const captions::Speech& speech, const captions::Request&, Progress&, captions::TranscriptionWatch&, std::vector<captions::Transcript>&) override {
        heard = speech.samples;
        return Status::success();
    }
    bool heardAnything() const { return std::any_of(heard.begin(), heard.end(), [](float sample) { return sample != 0; }); }
};

}  // namespace

TEST(a_model_is_imported_with_its_pictures) {
    Desk desk;
    const studio::PickedFile model{"mtllib car.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl a\nf 1 2 3\n", "car.obj"}, material{"newmtl a\nmap_Kd car.png\n", "car.mtl"}, picture{"a picture", "car.png"};
    desk.import({picture, model, material}, ImportAs::Body);
    CHECK_EQ(size_t{1}, desk.project().assets.size());
    const timeline::Asset asset = desk.project().assets.at(0);
    CHECK(asset.kind == timeline::AssetKind::Model && asset.name == "car.obj");
    CHECK(desk.session->takeMessage().empty());
    media::ModelPtr read;
    CHECK(media::loadModel(desk.tools.library, asset.path, read).ok());
    CHECK(read && read->pictures.size() == 1 && read->pictures[0] && read->missing.empty());
    // Only that one file stays in the project.
    CHECK_EQ(1, static_cast<int>(std::distance(std::filesystem::directory_iterator(desk.device.store.mediaFolder(desk.id)), std::filesystem::directory_iterator())));

    // Without its picture it comes too, and says so.
    desk.import({model, material}, ImportAs::Body);
    CHECK_EQ(size_t{2}, desk.project().assets.size());
    CHECK(desk.session->takeMessage().find("car.png") != std::string::npos);
    // A picture alone is no model.
    desk.import({picture}, ImportAs::Body);
    CHECK_EQ(size_t{2}, desk.project().assets.size());
}

TEST(imported_videos_follow_each_other_and_give_the_shape) {
    Desk desk;
    desk.import({kVideo, kVideo}, ImportAs::Main);
    CHECK_EQ(size_t{2}, desk.project().main().clips.size());
    CHECK_EQ(20 * kSecond, desk.project().duration());
    CHECK_EQ(16, desk.project().canvas.ratioWidth);
    // Two files of one name both stay.
    int files = 0;
    for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(desk.device.store.mediaFolder(desk.id))) files++;
    CHECK_EQ(2, files);
}

TEST(a_file_that_cannot_be_read_does_not_stop_the_others) {
    Desk desk;
    desk.import({{"content://3", "letter.txt"}, kVideo}, ImportAs::Main);
    CHECK_EQ(size_t{1}, desk.project().main().clips.size());
    CHECK_EQ(std::string("letter.txt: No such file"), desk.session->takeMessage());
}

TEST(a_video_can_be_replaced_and_music_added) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.import({kMusic}, ImportAs::Sound);
    CHECK_EQ(size_t{2}, desk.project().tracks.size());
    CHECK(desk.session->selected() != nullptr);
    desk.session->undo();
    CHECK_EQ(size_t{1}, desk.project().tracks.size());
    CHECK(desk.session->selected() == nullptr);
}

TEST(a_session_saves_what_was_edited) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    const timeline::ClipId clip = desk.project().main().clips.front().id;
    desk.session->seek(4 * kSecond);
    CHECK(desk.session->change(edit::Editor::Change([&](timeline::Project& project) { return edit::split(project, clip, 4 * kSecond); })));
    desk.open();
    CHECK_EQ(size_t{2}, desk.project().main().clips.size());
}

TEST(what_could_not_be_saved_is_saved_later) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.session->save();
    // Something lies where the new file is written first, as if the storage were full.
    const std::string blocked = files::join(files::join(desk.device.folder.path(), desk.id), "project.json.part");
    std::filesystem::create_directory(blocked);
    desk.session->change([](timeline::Project& project) { project.name = "Kept"; });
    desk.session->save();
    CHECK(!desk.session->takeMessage().empty());
    std::filesystem::remove(blocked);
    desk.session->save();
    CHECK(desk.session->takeMessage().empty());
    timeline::Project saved;
    CHECK(desk.device.store.load(desk.id, saved).ok());
    CHECK_EQ(std::string("Kept"), saved.name);
}

TEST(work_that_runs_out_of_memory_fails_and_the_program_goes_on) {
    studio::Worker worker([] {});
    std::string problem;
    worker.run("Too much", [](Progress&) -> Status { throw std::bad_alloc(); }, [&](const Status& status) { problem = status.message(); });
    fakes::finish(worker);
    CHECK(!problem.empty());
}

TEST(files_nobody_uses_are_gone_when_a_project_opens_again) {
    Desk desk;
    desk.import({kVideo, kMusic}, ImportAs::Main);
    desk.session->undo();
    desk.import({kVideo}, ImportAs::Main);
    desk.open();
    int files = 0;
    for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(desk.device.store.mediaFolder(desk.id))) files++;
    CHECK_EQ(1, files);
    CHECK(files::read(desk.project().assets.front().path).has_value());
}

TEST(a_file_with_the_name_of_one_that_is_gone_is_looked_at_anew) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.session->change([](timeline::Project& project) { project.main().clips.clear(); });
    desk.open();  // the file goes, for nobody uses it
    CHECK(files::entriesOf(desk.device.store.mediaFolder(desk.id)).empty());

    // Another video of the same name, as a second recording may have it.
    desk.device.library.files["video.mp4"] = samples::video("video.mp4", 3 * kSecond, false);
    desk.import({kVideo}, ImportAs::Main);
    CHECK_EQ(size_t{1}, desk.project().main().clips.size());
    CHECK_EQ(3 * kSecond, desk.project().main().clips.front().duration);
    CHECK_EQ(size_t{1}, desk.project().assets.size());
    CHECK(!desk.project().assets.front().hasAudio);
}

TEST(a_new_project_has_a_name_of_its_own) {
    fakes::Device device;
    studio::Tools tools = device.tools();
    std::string first, second, third;
    CHECK(studio::newProject(tools, {}, first).ok() && studio::newProject(tools, {}, second).ok());
    CHECK(device.store.remove(first).ok());
    CHECK(studio::newProject(tools, {}, third).ok());
    timeline::Project a, b;
    CHECK(device.store.load(second, a).ok() && device.store.load(third, b).ok());
    CHECK_EQ(std::string("Project 2"), a.name);
    CHECK_EQ(std::string("Project 3"), b.name);
}

TEST(a_slider_is_one_step_to_undo) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.session->select(desk.project().main().clips.front().id);
    for (const float volume : {0.8f, 0.5f, 0.2f}) {
        desk.session->tweak("volume", [&](timeline::Clip& clip, Micros) { clip.sound.volume = volume; });
    }
    desk.session->release();
    CHECK_EQ(0.2f, desk.project().main().clips.front().sound.volume.at(0));
    desk.session->undo();
    CHECK_EQ(1.0f, desk.project().main().clips.front().sound.volume.at(0));
}

TEST(playing_ends_where_the_project_ends) {
    Desk desk;
    desk.session->play();
    CHECK(!desk.session->playing());  // nothing to play
    desk.device.library.files["video.mp4"].duration = kSecond / 10;
    desk.import({kVideo}, ImportAs::Main);
    desk.session->play();
    CHECK(desk.session->playing());
    for (int i = 0; i < 2000 && desk.session->playing(); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        desk.session->update();
    }
    CHECK(!desk.session->playing());
    CHECK_EQ(desk.project().duration(), desk.session->playhead());
}

TEST(any_recognizer_makes_captions) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    studio::transcribe(*desk.session, desk.worker, std::make_shared<OneWord>(), {.language = "auto", .alsoEnglish = true});
    fakes::finish(desk.worker);
    const auto cues = captions::fromProject(desk.project(), "en");
    CHECK(captions::languagesOf(desk.project()) == (std::vector<std::string>{"pt", "en"}));
    CHECK_EQ(size_t{1}, cues.size());
    CHECK_EQ(std::string("hello"), cues.front().text);
    studio::exportSubtitles(*desk.session, ".srt", "en");
    CHECK_EQ(std::string("1\n00:00:01,000 --> 00:00:02,000\nhello\n\n"), desk.device.phone.saved);
}

TEST(captions_are_written_from_a_voice_on_an_audio_layer) {
    Desk desk;
    desk.import({kMusic}, ImportAs::Sound);
    CHECK_EQ(size_t{1}, desk.project().assets.size());
    const auto hears = [&desk] {
        const auto listener = std::make_shared<Listener>();
        studio::transcribe(*desk.session, desk.worker, listener, {});
        fakes::finish(desk.worker);
        return listener->heardAnything();
    };
    CHECK(hears());
    // One that is muted is not listened to.
    const auto mute = [&desk](bool muted) {
        desk.session->change([muted](timeline::Project& project) {
            for (timeline::Track& track : project.tracks) track.muted = muted && track.kind == timeline::TrackKind::Audio;
        });
    };
    mute(true);
    CHECK(!hears());
    mute(false);
    CHECK(hears());
    // Songs can be left out.
    desk.tools.preferences.change([](storage::Preferences& to) { to.captionAudioLayers = false; });
    CHECK(!hears());
}

TEST(a_model_is_checked_before_it_is_kept) {
    Desk desk;
    const auto bring = [&](const char* contents) {
        // The fake phone "copies" the address itself into the file.
        studio::importModel(*desk.session, desk.worker, {contents, "ggml-base.bin"});
        fakes::finish(desk.worker);
    };
    bring("<html>");
    CHECK(!studio::hasModel(desk.tools));
    bring("lmgg and the rest");
    CHECK(studio::hasModel(desk.tools));
    bring("<html>");
    CHECK(studio::hasModel(desk.tools));  // the good one stays
}

TEST(a_model_from_the_network_must_be_the_one_that_was_meant) {
    Desk desk;
    CHECK_EQ(std::string("pt+en"), studio::spokenLanguage(desk.tools));
    captions::SpeechModel model = captions::speechModels().front();
    desk.device.phone.served = "abc";
    studio::downloadModel(*desk.session, desk.worker, model);
    fakes::finish(desk.worker);
    CHECK(!studio::hasModel(desk.tools));
    model.sha256 = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    studio::downloadModel(*desk.session, desk.worker, model);
    fakes::finish(desk.worker);
    CHECK(studio::hasModel(desk.tools));
    CHECK(desk.device.phone.page.starts_with("https://") && desk.device.phone.page.ends_with(".bin"));
}

TEST(leveled_clips_are_as_loud_as_each_other) {
    Desk desk;
    desk.import({kMusic}, ImportAs::Sound);
    studio::levelVolume(*desk.session, desk.worker);
    fakes::finish(desk.worker);
    CHECK(std::abs(desk.session->selected()->sound.volume.at(0) - 0.126f / 0.3535f) < 0.01f);
}

TEST(a_translation_goes_through_the_clipboard) {
    Desk desk;
    desk.session->change([](timeline::Project& project) { captions::addToProject(project, {{0, kSecond, "bom dia", {}}}, true, "pt"); });
    studio::copyForTranslation(*desk.session, "pt", "es");
    CHECK(desk.device.phone.copied.find("1| bom dia") != std::string::npos);
    desk.device.phone.copied = "1| buenos días";
    studio::pasteTranslation(*desk.session, "pt", "es");
    CHECK_EQ(std::string("buenos días"), captions::fromProject(desk.project(), "es").front().text);
}

TEST(a_clip_is_reversed_once_and_then_only_turned_around) {
    fakes::Device device;
    device.library.files["video reversed.mp4"] = samples::video();
    device.library.files["video"] = samples::video();
    studio::Tools tools = device.tools();
    studio::Worker worker(tools.wake);
    samples::ThreeClips s;
    studio::Session session(tools, "p", s.project);
    session.select(s.b);
    const auto assetOf = [&] { return session.project().clip(s.b)->as<timeline::MediaContent>()->asset; };
    const timeline::AssetId original = assetOf();
    studio::reverseClip(session, worker);
    fakes::finish(worker);
    const timeline::AssetId reversed = assetOf();
    CHECK(reversed != original);
    CHECK(session.project().asset(reversed) != nullptr && session.project().asset(reversed)->reversedOf == original);
    CHECK_EQ(size_t{1200}, device.writers.written.pictures.size());  // 10 s at 60: the copy to read from, and the file
    CHECK(files::write(session.project().asset(original)->path, "video").ok());
    studio::reverseClip(session, worker);
    CHECK(!worker.busy());
    CHECK(assetOf() == original);
    std::remove(session.project().asset(original)->path.c_str());
}

TEST(a_clip_is_stabilized_after_one_look_at_its_file) {
    fakes::Device device;
    studio::Tools tools = device.tools();
    studio::Worker worker(tools.wake);
    samples::ThreeClips s;
    studio::Session session(tools, "p", s.project);
    session.select(s.b);
    studio::stabilize(session, worker);
    fakes::finish(worker);
    CHECK(session.selected()->as<timeline::MediaContent>()->steady > 0);
    CHECK(studio::motionKnown(session.project(), *session.selected()));
    session.select(s.c);  // of the same file
    studio::stabilize(session, worker);
    CHECK(!worker.busy());
    CHECK(session.selected()->as<timeline::MediaContent>()->steady > 0);
}

TEST(silences_are_cut_out_in_one_step) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    studio::cutSilences(*desk.session, desk.worker, {});  // a tone that never stops
    fakes::finish(desk.worker);
    CHECK_EQ(10 * kSecond, desk.project().duration());
}

TEST(silences_are_cut_out_of_an_audio_layer) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.import({kMusic}, ImportAs::Sound);
    const auto voice = [&desk]() -> const timeline::Track& { return desk.project().tracks.back(); };
    const timeline::ClipId id = voice().clips.front().id;
    constexpr Micros length = 10 * kSecond;
    desk.session->change([id](timeline::Project& project) {
        timeline::Clip& clip = *project.clip(id);
        clip.start = 2 * kSecond;
        clip.duration = length;
        for (const auto& [at, loud] : {std::pair{3 * kSecond, 1.0f}, {3 * kSecond + kSecond / 10, 0.0f}, {6 * kSecond, 0.0f}, {6 * kSecond + kSecond / 10, 1.0f}}) clip.sound.volume.addKey({at, loud});
    });
    studio::cutSilences(*desk.session, desk.worker, {}, id);
    fakes::finish(desk.worker);
    CHECK_EQ(size_t{2}, voice().clips.size());
    CHECK(voice().clips[0].start == 2 * kSecond && voice().clips[0].end() == voice().clips[1].start);
    const Micros gone = 2 * kSecond + length - voice().clips.back().end();
    CHECK(gone > 2 * kSecond && gone < 3 * kSecond + kSecond / 2);
    CHECK_EQ(size_t{1}, desk.project().main().clips.size());
    desk.session->undo();
    CHECK_EQ(size_t{1}, voice().clips.size());
}

TEST(shorter_silences_are_cut_when_asked) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.import({kMusic}, ImportAs::Sound);
    const auto voice = [&desk]() -> const timeline::Track& { return desk.project().tracks.back(); };
    const timeline::ClipId id = voice().clips.front().id;
    constexpr Micros length = 6 * kSecond, tick = kSecond / 100, ramp = kSecond / 10;
    // Silent for 0.3 s at 2 s and for 0.6 s at 4 s: a small part of the whole.
    desk.session->change([id](timeline::Project& project) {
        timeline::Clip& clip = *project.clip(id);
        clip.start = 0;
        clip.duration = length;
        for (const auto& [from, to] : {std::pair{2 * kSecond, 2 * kSecond + 30 * tick}, {4 * kSecond, 4 * kSecond + 60 * tick}}) {
            for (const auto& [at, loud] : {std::pair{from - ramp, 1.0f}, {from, 0.0f}, {to, 0.0f}, {to + ramp, 1.0f}}) clip.sound.volume.addKey({at, loud});
        }
    });
    const auto piecesWith = [&](const studio::SilenceRule& rule) {
        studio::cutSilences(*desk.session, desk.worker, rule, id);
        fakes::finish(desk.worker);
        const size_t pieces = voice().clips.size();
        const Micros gone = length - voice().clips.back().end();
        if (pieces > 1) desk.session->undo();
        return std::pair{pieces, gone};
    };
    CHECK_EQ(size_t{1}, piecesWith({}).first);
    CHECK_EQ(size_t{2}, piecesWith({0.4f, 0.1f}).first);
    const auto [pieces, gone] = piecesWith({0.2f, 0.05f});
    CHECK_EQ(size_t{3}, pieces);
    CHECK(gone > 60 * tick && gone < 90 * tick);  // 0.9 s and a little of the ramps, without 0.05 s around each
    CHECK(piecesWith({0.2f, 0}).second > gone);
}

TEST(captions_of_one_layer_leave_the_others) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.import({kMusic}, ImportAs::Sound);
    const timeline::ClipId voice = desk.project().tracks.back().clips.front().id;
    desk.session->change([voice](timeline::Project& project) {
        project.clip(voice)->start = 5 * kSecond;
        captions::addToProject(project, {{0, kSecond, "before", {}}, {6 * kSecond, 7 * kSecond, "old", {}}}, false, "pt");
    });
    studio::transcribe(*desk.session, desk.worker, std::make_shared<OneWord>(), {}, voice);
    fakes::finish(desk.worker);
    const auto cues = captions::fromProject(desk.project(), "pt");
    CHECK_EQ(size_t{2}, cues.size());
    CHECK(cues.front().text == "before" && cues.back().text == "olá" && cues.back().start == 6 * kSecond);
    const auto listener = std::make_shared<Listener>();
    studio::transcribe(*desk.session, desk.worker, listener, {}, voice);
    fakes::finish(desk.worker);
    CHECK(listener->heardAnything());
    CHECK_EQ(desk.project().clip(voice)->duration / kSecond, static_cast<Micros>(listener->heard.size()) / captions::Speech::kRate);
}

TEST(an_import_shows_how_far_it_is_within_each_file) {
    Desk desk;
    desk.import({kVideo, kVideo}, ImportAs::Main);
    CHECK(desk.device.phone.copying == (std::vector<float>{0.25f, 0.75f}));
}

TEST(an_import_that_is_cancelled_leaves_nothing) {
    Desk desk;
    desk.device.phone.onCopy = [](Progress& progress) { progress.cancel(); };
    desk.import({kVideo, kVideo}, ImportAs::Main);
    CHECK_EQ(size_t{1}, desk.device.phone.copying.size());
    CHECK_EQ(size_t{0}, desk.project().main().clips.size());
    CHECK_EQ(std::string(), desk.session->takeMessage());
}

TEST(a_picture_is_kept_whatever_the_project_is_called) {
    for (const std::string& name : {std::string("a/b"), std::string("../../up"), std::string(300, 'x')}) {
        Desk desk;
        desk.import({kVideo}, ImportAs::Main);
        desk.session->change([&](timeline::Project& project) { project.name = name; });
        bool kept = false;
        studio::saveStill(desk.tools, desk.worker, desk.project(), 0, [&](const Status& status, const std::string&) { kept = status.ok(); });
        fakes::finish(desk.worker);
        CHECK(kept);
        CHECK(!files::exists(files::join(desk.device.folder.path(), "../up.png")));
    }
}

TEST(a_movie_chosen_as_subtitles_is_refused) {
    Desk desk;
    const std::string cue = "1\n00:00:01,000 --> 00:00:02,000\nhello\n\n";
    studio::importSubtitles(*desk.session, desk.worker, {cue + std::string(17 << 20, 'x'), "movie.mp4"}, true);
    fakes::finish(desk.worker);
    CHECK(captions::fromProject(desk.project(), "").empty());
    studio::importSubtitles(*desk.session, desk.worker, {cue, "a.srt"}, true);
    CHECK(captions::fromProject(desk.project(), "").empty());  // the screen does not wait for a slow file
    fakes::finish(desk.worker);
    CHECK_EQ(size_t{1}, captions::fromProject(desk.project(), "").size());
}

TEST(subtitles_that_cannot_be_copied_say_why) {
    Desk desk;
    desk.device.phone.onCopy = [](Progress& progress) { progress.cancel(); };
    studio::importSubtitles(*desk.session, desk.worker, {"1\n00:00:01,000 --> 00:00:02,000\nhello\n", "a.srt"}, true);
    fakes::finish(desk.worker);
    CHECK_EQ(std::string(), desk.session->takeMessage());  // who cancels needs no message, least of all a wrong one
}

namespace {

// The points a ready shape gets when somebody wants to move them.
timeline::ShapeContent withPoints(Desk& desk, const timeline::ShapeContent& shape) {
    desk.session->change([&](timeline::Project& project) { desk.session->select(edit::addClip(project, shape, 0, kSecond)); });
    CHECK(studio::toPath(*desk.session).ok());
    return *desk.session->selected()->as<timeline::ShapeContent>();
}

timeline::ShapeContent plainShape(const render::OutlineEntry& entry) {
    timeline::ShapeContent shape;
    shape.outline = entry.id;
    shape.width = shape.height = 1;
    for (size_t i = 0; i < shape.dials.size(); i++) shape.dials[i] = entry.dials[i].start;
    return shape;
}

bool hasNodeAt(const timeline::ShapeContent& shape, float x, float y) {
    const auto& nodes = shape.path.front().nodes;
    return std::any_of(nodes.begin(), nodes.end(), [&](const timeline::Node& node) { return std::hypot(node.x.base() - x, node.y.base() - y) < 0.002f; });
}

}  // namespace

TEST(a_circle_has_a_point_on_each_side) {
    Desk desk;
    const timeline::ShapeContent circle = withPoints(desk, plainShape(*render::findOutline("ellipse")));
    const auto& nodes = circle.path.front().nodes;
    CHECK_EQ(size_t{4}, nodes.size());
    CHECK(hasNodeAt(circle, 0, -1) && hasNodeAt(circle, 1, 0) && hasNodeAt(circle, 0, 1) && hasNodeAt(circle, -1, 0));
    CHECK(std::fabs(nodes.front().y.base() + 1) < 0.001f);  // it begins at the top
    for (const timeline::Node& node : nodes) {
        CHECK(node.smooth);
        CHECK(std::fabs(std::hypot(node.outX.base(), node.outY.base()) - 0.5523f) < 0.004f);
        CHECK(std::fabs(node.inX.base() + node.outX.base()) < 0.002f && std::fabs(node.inY.base() + node.outY.base()) < 0.002f);
    }
}

TEST(points_do_not_change_a_ready_shape) {
    Desk desk;
    for (const render::OutlineEntry& entry : render::outlines()) {
        if (entry.draw == nullptr) continue;
        const timeline::ShapeContent before = plainShape(entry), after = withPoints(desk, before);
        const auto way = render::wayOf(after.path.front(), 0, 2, 2).points;
        float most = 0;
        for (const render::OutlinePoint& point : render::outlineAt(before, 0, 200)) {
            float nearest = 10;
            for (size_t i = 1; i < way.size(); i++) {
                const float ex = way[i].x - way[i - 1].x, ey = way[i].y - way[i - 1].y;
                const float t = std::clamp(((point.x - way[i - 1].x) * ex + (point.y - way[i - 1].y) * ey) / std::max(ex * ex + ey * ey, 1e-9f), 0.0f, 1.0f);
                nearest = std::min(nearest, std::hypot(point.x - way[i - 1].x - ex * t, point.y - way[i - 1].y - ey * t));
            }
            most = std::max(most, nearest);
        }
        if (most >= 0.02f) std::printf("%s is off by %f\n", std::string(entry.id).c_str(), static_cast<double>(most));
        CHECK(most < 0.02f);
    }
}

TEST(points_of_even_shapes_are_even_too) {
    Desk desk;
    for (const char* id : {"rectangle", "ellipse", "polygon", "star", "flower", "gear", "heart", "drop", "cross"}) {
        const timeline::ShapeContent shape = withPoints(desk, plainShape(*render::findOutline(id)));
        // Each point has another one on the other side.
        for (const timeline::Node& node : shape.path.front().nodes) CHECK(hasNodeAt(shape, -node.x.base(), node.y.base()));
    }
}

TEST(the_number_of_points_follows_the_form) {
    Desk desk;
    const auto count = [&](std::string_view id, float first) {
        timeline::ShapeContent shape = plainShape(*render::findOutline(id));
        if (first > 0) shape.dials[0] = first;
        return withPoints(desk, shape).path.front().nodes.size();
    };
    CHECK_EQ(size_t{4}, count("rectangle", 0));
    CHECK_EQ(size_t{10}, count("star", 5));
    CHECK_EQ(size_t{12}, count("flower", 6));  // tips and valleys
    CHECK_EQ(size_t{4}, count("heart", 0));
    CHECK_EQ(size_t{4}, count("drop", 0));
    CHECK_EQ(size_t{4}, count("moon", 0));
    CHECK_EQ(size_t{4}, count("ellipse", 0.5f));  // the middle, both ends and the side
    CHECK_EQ(size_t{8}, count("wave", 3));        // three hills, three valleys and two ends
    CHECK_EQ(size_t{13}, count("spiral", 3));
    timeline::ShapeContent tip = plainShape(*render::findOutline("rectangle"));
    tip.dials[1] = 1;
    CHECK_EQ(size_t{3}, withPoints(desk, tip).path.front().nodes.size());
}

TEST(playing_waits_for_the_picture) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    desk.device.library.slowMs = 200;
    studio::Session& session = *desk.session;
    session.seek(kSecond / 2);
    session.play();
    CHECK(session.playing());
    const auto begin = std::chrono::steady_clock::now();
    const auto gone = [&] { return std::chrono::steady_clock::now() - begin; };
    while (gone() < std::chrono::milliseconds(120)) {
        session.update();
        CHECK_EQ(kSecond / 2, session.playhead());
    }
    while (session.playhead() == kSecond / 2 && gone() < std::chrono::seconds(5)) {
        session.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(session.playhead() > kSecond / 2);
    CHECK(gone() < std::chrono::milliseconds(1400));

    // Who changes their mind meanwhile stays where they are.
    session.seek(kSecond);
    CHECK(!session.playing());
    session.play();
    session.pause();
    CHECK(!session.playing());
    session.update();
    CHECK_EQ(kSecond, session.playhead());
}

TEST(playing_goes_on_after_the_program_was_left) {
    Desk desk;
    desk.import({kVideo}, ImportAs::Main);
    studio::Session& session = *desk.session;
    for (int turn = 0; turn < 5; turn++) {
        const Micros from = kSecond / 4 * (5 - turn);
        session.seek(from);
        session.play();
        for (int i = 0; i < 2000 && session.playhead() <= from; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            session.update();
        }
        CHECK(session.playhead() > from);
        if (turn % 2 == 0) session.play();  // twice is once
        session.pause();
        session.stage().leave();
        const Micros left = session.playhead();
        session.update();
        CHECK_EQ(left, session.playhead());
    }
}

TEST(the_beat_of_one_clip_is_that_of_no_other) {
    Desk desk;
    desk.device.library.files["music.mp3"] = samples::music(kSecond);
    desk.import({kMusic}, ImportAs::Sound);
    const timeline::ClipId first = desk.project().tracks.back().clips.front().id;
    timeline::ClipId second = timeline::ClipId::None;
    desk.session->change([&](timeline::Project& project) {
        project.clip(first)->start = 2 * kSecond;
        second = edit::addMedia(project, project.assets.front().id, 5 * kSecond);
        project.clip(first)->sound.beats = {kSecond};
    });
    const auto hitsOf = [&](timeline::ClipId only) {
        std::vector<Micros> hits;
        studio::findRhythm(*desk.session, desk.worker, only, [&](std::shared_ptr<const audio::Rhythm> found) { hits = found->hits; });
        fakes::finish(desk.worker);
        return hits;
    };
    const auto isNear = [](const std::vector<Micros>& hits, Micros time) { return !hits.empty() && std::all_of(hits.begin(), hits.end(), [&](Micros hit) { return std::abs(hit - time) < 3 * kSecond / 2; }); };
    CHECK(isNear(hitsOf(first), 2 * kSecond));
    CHECK(isNear(hitsOf(second), 5 * kSecond));
    CHECK(!isNear(hitsOf(timeline::ClipId::None), 2 * kSecond));  // both
    CHECK(studio::clearMarks(*desk.session));  // also what older versions left in a clip
    CHECK(desk.project().clip(first)->sound.beats.empty() && !studio::clearMarks(*desk.session));
}
