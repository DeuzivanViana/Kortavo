#pragma once

#include <string>

#include "base/progress.h"
#include "engine/devices.h"
#include "media/media_library.h"
#include "timeline/project.h"

namespace kortavo::engine {

// Fine sees thinner hair and smaller people, and takes almost twice as long.
enum class CutOutDetail { Fast, Fine };

// Finds the people in every picture of the file between two moments, or in the photo, and writes their mattes to `path`, on
// the thread that calls it. What is unfinished is deleted.
Status findPeople(const timeline::Asset& asset, Micros from, Micros to, CutOutDetail detail, const std::string& path, media::MediaLibrary& library, Graphics& graphics, Progress& progress);

}  // namespace kortavo::engine
