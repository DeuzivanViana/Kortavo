#pragma once

#include "captions/cue_layout.h"
#include "captions/transcriber.h"
#include "media/media_library.h"
#include "timeline/project.h"

namespace kortavo::engine {

// The sound of the project the way a recognizer wants it. Without the audio tracks when `audioTracksToo` is
// false: songs only make it harder to understand what is said in the videos.
Status listen(const timeline::Project& project, bool audioTracksToo, media::MediaLibrary& library, Progress& progress, captions::Speech& speech);

// The whole way from the project to captions, for a worker thread: listens, asks the recognizer, and cuts what it
// understood into captions that can be read. Every recognizer goes this way.
Status transcribe(const timeline::Project& project, bool audioTracksToo, captions::Transcriber& transcriber, const captions::Request& request, media::MediaLibrary& library,
                  Progress& progress, captions::TranscriptionWatch& watch, std::vector<captions::Transcript>& found);

}  // namespace kortavo::engine
