#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "audio/mixer.h"
#include "engine/devices.h"

namespace kortavo::engine {

// Plays the sound of a project and is the clock of the preview: pictures follow what is heard, because an ear notices
// a gap that an eye does not.
//
// Sound never begins or ends in the middle of a wave, which would click: it fades for a moment at a pause, and when a
// busy phone has no more of it. The loudspeaker is closed a little after a pause, when all of that was heard.
class Player {
public:
    Player(media::MediaLibrary& library, AudioOutput& output);
    ~Player();

    // May change while it plays.
    void setProject(std::shared_ptr<const timeline::Project> project);
    // Mixes what comes first and opens the loudspeaker, so that play() from there is heard at once.
    void prepare(Micros from);
    bool isReady() const;
    void play(Micros from);
    void pause();
    bool playing() const { return playing_; }
    // The time that is heard now.
    Micros position() const;
    // How well the phone keeps up.
    struct Health {
        Micros ahead = 0;  // sound that is ready
        int gaps = 0;      // times there was none, since play()
    };
    Health health() const;

private:
    using Clock = std::chrono::steady_clock;

    void work();                                  // the mixing thread, which also opens and closes the loudspeaker
    void begin(Micros from, bool waits);
    void startClock();
    void closeOutput(std::unique_lock<std::mutex>& lock);
    void openOutput(std::unique_lock<std::mutex>& lock);
    void mixBlock(std::unique_lock<std::mutex>& lock, std::vector<float>& block);
    bool hasRoom() const;
    size_t take(float* samples, size_t frames);   // the thread of the loudspeaker
    size_t takeWhole(float* samples, size_t frames);
    void copyOut(float* samples, size_t count);
    void correctClock(Micros heard);
    Micros positionNow() const;

    AudioOutput& output_;
    audio::Mixer mixer_;  // used by the mixing thread only
    std::atomic<bool> playing_{false};

    mutable std::mutex mutex_;  // of everything below
    std::condition_variable changed_;
    std::shared_ptr<const timeline::Project> project_;
    std::vector<float> ring_;
    size_t readAt_ = 0, filled_ = 0;  // in samples
    size_t wanted_ = 0;               // so much must be there before sound begins
    int gaps_ = 0;
    bool waits_ = false;              // prepared, and not yet playing
    bool deaf_ = false;               // the loudspeaker does not open
    bool flows_ = false;              // sound comes out; otherwise it waits until there is enough of it
    uint64_t run_ = 0;                // a new one with each play(): what was mixed for the last is of no use
    Micros mixedTo_ = 0, heardTo_ = 0;
    Micros clockTime_ = 0;  // the position at clockStart_
    Clock::time_point clockStart_, closeAt_;
    mutable Micros shown_ = 0;  // the latest position told: time never goes back while it plays
    bool isStale_ = false;      // a deep loudspeaker still has sound of the last run
    bool clockRuns_ = false, isOpen_ = false, ends_ = false;
    std::thread thread_;
};

}  // namespace kortavo::engine
