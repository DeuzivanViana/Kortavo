// What the engine needs from the device besides codecs. platform/ implements it.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "base/status.h"
#include "base/time.h"
#include "render/frame_painter.h"

namespace kortavo::engine {

// The loudspeaker. It asks for sound on a thread of its own, which must never wait.
class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    // Writes pairs of samples at media::kSampleRate and returns how many. The rest is silence.
    using Fill = std::function<size_t(float* samples, size_t frames)>;
    // False when there is no way to play.
    virtual bool start(Fill fill) = 0;
    // At once: what is still to be heard is dropped.
    virtual void stop() = 0;
    // How long after it was asked for a sound is heard.
    virtual Micros latency() const = 0;
    // It keeps so much sound ahead that it can wait: where `fill` has nothing yet, it asks again a little later instead
    // of being silent.
    virtual bool isDeep() const { return false; }
    // How many times it ran out of sound since start().
    virtual int gaps() const { return 0; }
};

// The microphone.
class SoundRecorder {
public:
    virtual ~SoundRecorder() = default;
    // Asks for the permission when it is missing, and then `started` comes later.
    virtual void start(const std::string& path, std::function<void(const Status&)> started) = 0;
    // The file is complete afterwards.
    virtual Status stop() = 0;
    virtual float level() const = 0;  // 0 to 1, for a meter
};

// Paints without a window, on whatever thread made it: an OpenGL context of its own.
class OffscreenPainter {
public:
    virtual ~OffscreenPainter() = default;
    virtual Pixels paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) = 0;
};

class Graphics {
public:
    virtual ~Graphics() = default;
    // For the OpenGL context that is current.
    virtual std::unique_ptr<render::FramePainter> makePainter() = 0;
    // Null when the device gives no other context.
    virtual std::unique_ptr<OffscreenPainter> makeOffscreen() = 0;
    // Of the chip, for the user; for the context that is current.
    virtual std::string name() const = 0;
};

}  // namespace kortavo::engine
