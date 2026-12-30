#include "studio/rhythm.h"

#include <algorithm>

#include "audio/mixer.h"

namespace kortavo::studio {
namespace {

constexpr size_t kBlock = 4800;

// Voices and the sound of videos only hide the drums.
timeline::Project musicOf(timeline::Project project) {
    const auto isMusic = [](const timeline::Track& track) { return track.kind == timeline::TrackKind::Audio && !track.muted && !track.clips.empty(); };
    if (std::none_of(project.tracks.begin(), project.tracks.end(), isMusic)) return project;
    for (timeline::Track& track : project.tracks) {
        if (!isMusic(track)) track.clips.clear();
    }
    return project;
}

// Of all the project only this clip, where it is.
timeline::Project onlyClip(timeline::Project project, timeline::ClipId id) {
    for (timeline::Track& track : project.tracks) std::erase_if(track.clips, [id](const timeline::Clip& clip) { return clip.id != id; });
    return project;
}

}  // namespace

void findRhythm(Session& session, Worker& worker, timeline::ClipId only, std::function<void(std::shared_ptr<const audio::Rhythm>)> done) {
    session.pause();
    auto rhythm = std::make_shared<audio::Rhythm>();
    media::MediaLibrary& library = session.tools().library;
    worker.run(
        "Listening for the beat",
        [rhythm, &library, project = only == timeline::ClipId::None ? musicOf(session.project()) : onlyClip(session.project(), only)](Progress& progress) {
            const int64_t total = media::timeToSamples(project.duration());
            if (total == 0) return Status::failure("Add some music first");
            audio::Mixer mixer(library);
            audio::RhythmFinder finder;
            std::vector<float> block(kBlock * 2);
            progress.enter("Mixing the music and looking for hits");
            for (int64_t at = 0; at < total; at += static_cast<int64_t>(kBlock)) {
                if (progress.cancelled()) return Status::cancelled();
                mixer.mix(project, media::samplesToTime(at), block.data(), kBlock);
                finder.hear(block.data(), kBlock);
                progress.count(media::samplesToTime(at), media::samplesToTime(total), Progress::Unit::Micros);
            }
            *rhythm = finder.found();
            return rhythm->hits.empty() ? Status::failure("No clear beat here") : Status::success();
        },
        [&session, rhythm, done = std::move(done)](const Status& status) {
            if (!status.ok()) return session.say(status);
            done(rhythm);
        });
}

void markRhythm(Session& session, const audio::Rhythm& rhythm, audio::RhythmStep step) {
    session.change([&](timeline::Project& project) { project.markers = audio::momentsOf(rhythm, step); });
}

bool clearMarks(Session& session) {
    timeline::Project cleared = session.project();
    cleared.markers.clear();
    for (timeline::Track& track : cleared.tracks) {
        for (timeline::Clip& clip : track.clips) clip.sound.beats.clear();
    }
    if (cleared == session.project()) return false;
    session.change([&](timeline::Project& project) { project = std::move(cleared); });
    return true;
}

}  // namespace kortavo::studio
