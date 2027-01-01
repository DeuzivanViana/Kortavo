#include "studio/captioning.h"

#include <algorithm>
#include <cstdio>

#include "base/files.h"
#include "base/sha256.h"
#include "captions/caption_track.h"
#include "captions/languages.h"
#include "captions/speech_model.h"
#include "captions/spoken_language.h"
#include "captions/subtitle_file.h"
#include "captions/translation.h"
#include "engine/solo.h"
#include "engine/transcription.h"

namespace kortavo::studio {
namespace {

constexpr int64_t kLargestSubtitles = 16 << 20;  // bytes: more than any movie has

// The captions of one clip, whose words count from its beginning.
void writeOver(timeline::Project& project, timeline::ClipId id, const std::vector<captions::Transcript>& found) {
    const timeline::Clip* clip = project.clip(id);
    if (clip == nullptr) return;
    const Micros from = clip->start, to = clip->end();
    captions::replaceBetween(project, {}, from, to, "");  // of an unknown language: they would lie in the same place
    for (const captions::Transcript& transcript : found) {
        std::vector<captions::Cue> cues = transcript.cues;
        for (captions::Cue& cue : cues) {
            cue.start += from;
            cue.end += from;
        }
        captions::replaceBetween(project, cues, from, to, transcript.language);
    }
}

}  // namespace

void importSubtitles(Session& session, Worker& worker, const PickedFile& file, bool replace) {
    Tools& tools = session.tools();
    auto cues = std::make_shared<std::vector<captions::Cue>>();
    worker.run(
        "Reading the subtitles",
        [&tools, file, cues](Progress& progress) {
            const std::string path = files::freePath(tools.store.exportFolder(), "subtitles");
            Status status = tools.phone.copy(file.source, path, progress);
            // Any file can be chosen, and a movie would not fit into the memory.
            const bool isText = status.ok() && files::sizeOf(path) <= kLargestSubtitles;
            if (isText) *cues = captions::parse(files::read(path).value_or(""));
            std::remove(path.c_str());
            if (status.ok() && cues->empty()) status = Status::failure("There are no subtitles in this file. It must be .srt or .vtt");
            return status;
        },
        [&session, life = session.life(), cues, replace](const Status& status) {
            if (life.expired()) return;
            if (!status.ok()) return session.say(status);
            session.change([&](timeline::Project& project) { captions::addToProject(project, *cues, replace); });
            session.say(std::to_string(cues->size()) + " captions added");
        });
}

void exportSubtitles(Session& session, const std::string& extension, const std::string& language) {
    const std::vector<captions::Cue> cues = captions::fromProject(session.project(), language);
    if (cues.empty()) return session.say("There are no captions yet");
    Tools& tools = session.tools();
    const std::string path = files::join(tools.store.exportFolder(), files::safeName(session.project().name + (language.empty() ? "" : "." + language) + extension));
    Status status = files::write(path, extension == ".vtt" ? captions::toWebVtt(cues) : captions::toSubRip(cues));
    if (status.ok()) status = tools.phone.saveAs(path);
    session.say(status);
}

std::shared_ptr<const captions::TranscriptionWatch> transcribe(Session& session, Worker& worker, std::shared_ptr<captions::Transcriber> transcriber, const captions::Request& request,
                                                               timeline::ClipId only) {
    session.pause();
    auto found = std::make_shared<std::vector<captions::Transcript>>();
    auto watch = std::make_shared<captions::TranscriptionWatch>();
    media::MediaLibrary& library = session.tools().library;
    const bool isWhole = only == timeline::ClipId::None, writesText = transcriber->writesText(), audioLayersToo = !isWhole || session.tools().preferences.get().captionAudioLayers;
    worker.run(
        transcriber->name(),
        [found, watch, transcriber, request, audioLayersToo, &library, project = isWhole ? session.project() : engine::clipFromStart(session.project(), only)](Progress& progress) {
            return engine::transcribe(project, audioLayersToo, *transcriber, request, library, progress, *watch, *found);
        },
        [&session, found, writesText, isWhole, only](const Status& status) {
            if (!status.ok()) {
                session.say(status);
                return;
            }
            session.change([&](timeline::Project& project) {
                if (!isWhole) return writeOver(project, only, *found);
                // Captions of an unknown language would lie in the same place.
                captions::removeLanguage(project, "");
                for (const captions::Transcript& transcript : *found) captions::addToProject(project, transcript.cues, true, transcript.language);
            });
            if (!writesText) return session.say(std::to_string(found->front().cues.size()) + " phrases found. Tap each one to write it");
            std::string languages;
            for (const captions::Transcript& transcript : *found) languages += (languages.empty() ? "" : ", ") + std::string(captions::languageName(transcript.language));
            session.say(std::to_string(found->front().cues.size()) + " captions written: " + languages);
        });
    return watch;
}

bool hasModel(const Tools& tools) { return files::exists(tools.preferences.get().speechModel); }

std::string spokenLanguage(const Tools& tools) {
    const std::string& chosen = tools.preferences.get().speechLanguage;
    if (!chosen.empty()) return chosen;
    const std::string own = tools.phone.language();
    // Those two are told apart by listening.
    const std::vector<std::string> both = captions::candidatesOf(captions::kPortugueseOrEnglish);
    if (std::find(both.begin(), both.end(), own) != both.end()) return std::string(captions::kPortugueseOrEnglish);
    const auto known = captions::languages();
    return std::any_of(known.begin(), known.end(), [&own](const captions::Language& language) { return language.code == own; }) ? own : "auto";
}

namespace {

// Lets `bring` write a model to the path it gets, looks at it with `check` and keeps it.
void keepModel(Session& session, Worker& worker, std::string title, std::function<Status(const std::string& path, Progress&)> bring, std::function<Status(const std::string& path)> check) {
    session.pause();
    const std::string path = session.tools().preferences.beside("speech-model.bin");
    worker.run(
        std::move(title),
        [bring = std::move(bring), check = std::move(check), path](Progress& progress) {
            const std::string fresh = path + ".new";
            progress.enter("Receiving the file");
            Status status = bring(fresh, progress);
            if (status.ok()) {
                progress.enter("Trying to open the model");
                status = check(fresh);
            }
            if (status.ok() && std::rename(fresh.c_str(), path.c_str()) != 0) status = Status::failure("The model cannot be kept");
            if (!status.ok()) std::remove(fresh.c_str());
            return status;
        },
        [&session, path](const Status& status) {
            if (!status.ok()) return session.say(status);
            session.tools().preferences.change([&](storage::Preferences& to) { to.speechModel = path; });
            session.say("The model is ready");
        });
}

}  // namespace

void importModel(Session& session, Worker& worker, const PickedFile& file) {
    keepModel(
        session, worker, "Bringing the model in",
        [&phone = session.tools().phone, source = file.source](const std::string& path, Progress& progress) { return phone.copy(source, path, progress); },
        [](const std::string& path) { return captions::looksLikeModel(path) ? Status::success() : Status::failure("This is not a model for whisper.cpp. Its name begins with \"ggml-\""); });
}

void downloadModel(Session& session, Worker& worker, const captions::SpeechModel& model) {
    keepModel(
        session, worker, "Downloading " + std::string(model.name) + ", " + std::string(model.size),
        [&phone = session.tools().phone, address = captions::addressOf(model)](const std::string& path, Progress& progress) { return phone.download(address, path, progress); },
        [wanted = std::string(model.sha256)](const std::string& path) { return sha256Of(path) == wanted ? Status::success() : Status::failure("The download is damaged. Try again"); });
}

void copyForTranslation(Session& session, const std::string& from, const std::string& to) {
    const std::vector<captions::Cue> cues = captions::fromProject(session.project(), from);
    session.tools().phone.setClipboard(captions::toLines(cues, captions::languageName(to)));
    session.say("Copied. Paste it into a translator, copy the answer, and come back");
}

void pasteTranslation(Session& session, const std::string& from, const std::string& to) {
    const std::vector<captions::Cue> cues = captions::fromProject(session.project(), from);
    const std::vector<captions::Cue> translated = captions::fromLines(session.tools().phone.clipboard(), cues);
    if (translated.empty()) return session.say("The clipboard holds no translation of these captions");
    session.change([&](timeline::Project& project) { captions::addToProject(project, translated, true, to); });
    session.say(std::to_string(translated.size()) + " of " + std::to_string(cues.size()) + " captions in " + std::string(captions::languageName(to)));
}

}  // namespace kortavo::studio
