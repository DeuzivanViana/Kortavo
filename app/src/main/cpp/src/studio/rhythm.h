#pragma once

#include <functional>
#include <memory>

#include "audio/rhythm.h"
#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Listens to the music of the project, or to all of it when it has no audio track, and gives what it found to `done`.
void findRhythm(Session& session, Worker& worker, std::function<void(std::shared_ptr<const audio::Rhythm>)> done);
// Those moments become the marks of the project, instead of the ones there are.
void markRhythm(Session& session, const audio::Rhythm& rhythm, audio::RhythmStep step);

}  // namespace kortavo::studio
