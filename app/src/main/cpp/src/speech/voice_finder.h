#pragma once

#include <vector>

#include "base/progress.h"
#include "captions/spoken_language.h"

namespace kortavo::speech {

// Where somebody speaks, in order. A small network of its own tells a voice from music, steps and wind, which loudness
// cannot, and takes little time beside writing the words. Empty where nobody seems to, and after a cancel.
std::vector<captions::Stretch> findVoices(const captions::Speech& speech, const Progress& progress);

}  // namespace kortavo::speech
