#include "studio/silence.h"

#include <algorithm>
#include <limits>

#include "captions/speech_finder.h"
#include "edit/operations.h"
#include "engine/solo.h"
#include "engine/transcription.h"

namespace kortavo::studio {
namespace {

// Finds phrases as close to each other as the rule needs, and never coarser than captions do.
captions::SpeechFinder::Hearing hearingFor(const SilenceRule& rule) {
    captions::SpeechFinder::Hearing hearing;
    if (const Micros pause = fromSeconds(rule.shortest); pause < hearing.pause) {
        hearing.pause = pause;
        hearing.shortest = std::min(hearing.shortest, pause / 2);  // syllables stand alone then, and are no clicks
    }
    hearing.quietShare = 0.05f;  // whoever speaks fast pauses for a small part of the time
    hearing.longest = std::numeric_limits<Micros>::max();
    return hearing;
}

// What lies between the phrases, with a little air around each.
std::vector<edit::Span> silencesBetween(const std::vector<captions::Cue>& phrases, Micros end, const SilenceRule& rule) {
    std::vector<edit::Span> silences;
    const Micros shortest = fromSeconds(rule.shortest);
    Micros from = 0;
    const auto add = [&](Micros to, bool isAfterPhrase, bool isBeforePhrase) {
        if (to - from < shortest) return;
        const Micros air = std::min(fromSeconds(rule.air), (to - from) / 4);
        silences.push_back({from + (isAfterPhrase ? air : 0), to - (isBeforePhrase ? air : 0)});
    };
    for (size_t i = 0; i < phrases.size(); i++) {
        add(phrases[i].start, i > 0, true);
        from = phrases[i].end;
    }
    add(end, true, false);
    return silences;
}

}  // namespace

void cutSilences(Session& session, Worker& worker, const SilenceRule& rule, timeline::ClipId only) {
    const bool isWhole = only == timeline::ClipId::None;
    if (!isWhole && (session.project().clip(only) == nullptr || !session.mayMove(only))) return;
    session.pause();
    auto heard = std::make_shared<std::vector<captions::Transcript>>();
    media::MediaLibrary& library = session.tools().library;
    worker.run(
        "Looking for silences",
        [heard, &library, isWhole, rule, project = isWhole ? session.project() : engine::clipFromStart(session.project(), only)](Progress& progress) {
            captions::Speech speech;
            progress.beginPart(0, 0.9, "Mixing the sound");
            if (const Status status = engine::listen(project, !isWhole, library, progress, speech); !status.ok()) return status;
            progress.beginPart(0.9, 1, "Looking for speech");
            captions::TranscriptionWatch watch;  // nobody looks
            return captions::SpeechFinder(hearingFor(rule)).transcribe(speech, {}, progress, watch, *heard);
        },
        [&session, heard, isWhole, only, rule](const Status& status) {
            if (!status.ok()) return session.say(status);
            const std::vector<captions::Cue>& phrases = heard->front().cues;
            const timeline::Project& project = session.project();
            const timeline::Clip* clip = project.clip(only);
            if (!isWhole && clip == nullptr) return;
            const std::vector<timeline::Clip>& clips = project.main().clips;
            std::vector<edit::Span> silences = silencesBetween(phrases, !isWhole ? clip->duration : clips.empty() ? 0 : clips.back().end(), rule);
            if (phrases.empty() || silences.empty()) return session.say(phrases.empty() ? "Nobody seems to speak here" : "There are no silences this long");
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
