#pragma once

#include <whisper.h>

#include <string>

namespace kortavo::speech {

// How to open the model in `file` so that it tells when each word was said by where in the sound it listened while writing it.
// The times it writes by itself are a guess: a phrase that comes after 20 seconds of music often begins with the music.
whisper_context_params attentive(const std::string& file);

}  // namespace kortavo::speech
