#pragma once

#include <memory>

#include "engine/devices.h"

namespace kortavo::platform {

// The loudspeaker of Android with a third of a second of sound ahead, as players for music and movies have it: a phone
// that is busy with other apps may forget about this one for a while, and nothing is heard of that. Null where Android
// is too old for it.
std::unique_ptr<engine::AudioOutput> makeDeepSpeaker();

}  // namespace kortavo::platform
