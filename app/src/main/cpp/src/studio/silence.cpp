#include "studio/silence.h"

#include "captions/speech_finder.h"
#include "edit/operations.h"
#include "engine/solo.h"
#include "engine/transcription.h"

namespace kortavo::studio {
namespace {

constexpr Micros kBreath = kSecond * 15 / 100, kShortestSilence = kSecond / 2;

// What lies between the phrases, with a little air around each.
std::vector<edit::Span> silencesBetween(const std::vector<captions::Cue>& phrases, Micros end) {
    std::vector<edit::Span> silences;
    Micros from = 0;
    const auto add = [&](Micros to) {
        if (to - from >= kShortestSilence) silences.push_back({from, to});
    };
    for (const captions::Cue& phrase : phrases) {
        add(phrase.start - kBreath);
        from = std::max(from, phrase.end + kBreath);
    }
    add(end);
    return silences;
}

}  // namespace

void cutSilences(Session& session, Worker& worker, timeline::ClipId only) {
    const bool isWhole = only == timeline::ClipId::None;
    if (!isWhole && (session.project().clip(only) == nullptr || !session.mayMove(only))) return;
    session.pause();
    auto heard = std::make_shared<std::vector<captions::Transcript>>();
    media::MediaLibrary& library = session.tools().library;
    worker.run(
        "Looking for silences",
        [heard, &library, isWhole, project = isWhole ? session.project() : engine::clipFromStart(session.project(), only)](Progress& progress) {
            captions::Speech speech;
            progress.beginPart(0, 0.9, "Mixing the sound");
            if (const Status status = engine::listen(project, !isWhole, library, progress, speech); !status.ok()) return status;
            progress.beginPart(0.9, 1, "Looking for speech");
            captions::TranscriptionWatch watch;  // nobody looks
            return captions::SpeechFinder{}.transcribe(speech, {}, progress, watch, *heard);
        },
        [&session, heard, isWhole, only](const Status& status) {
            if (!status.ok()) return session.say(status);
            const std::vector<captions::Cue>& phrases = heard->front().cues;
            const timeline::Project& project = session.project();
            const timeline::Clip* clip = project.clip(only);
            if (!isWhole && clip == nullptr) return;
            const std::vector<timeline::Clip>& clips = project.main().clips;
            std::vector<edit::Span> silences = silencesBetween(phrases, !isWhole ? clip->duration : clips.empty() ? 0 : clips.back().end());
            if (phrases.empty() || silences.empty()) return session.say(phrases.empty() ? "Nobody seems to speak here" : "There are no silences to cut");
            Micros gone = 0;
            for (edit::Span& silence : silences) {
                gone += silence.to - silence.from;
                if (isWhole) continue;
                silence.from += clip->start;
                silence.to += clip->start;
            }
            const Micros before = project.duration();
            session.change([&](timeline::Project& changed) {
                if (isWhole) edit::cutOut(changed, silences);
                else edit::cutOut(changed, only, silences);
            });
            session.say(preciseClockText(isWhole ? before - session.project().duration() : gone) + " of silence cut out");
        });
}

}  // namespace kortavo::studio
