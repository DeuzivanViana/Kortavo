#include "engine/player.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "base/threads.h"

namespace kortavo::engine {
namespace {

constexpr size_t kBlock = 1024;                              // pairs mixed at once
constexpr size_t kRing = media::kSampleRate * 7 / 10 * 2;    // edits are heard soon, and slow phones keep up
constexpr size_t kCushion = media::kSampleRate * 3 / 20 * 2; // in samples: so much must be there before sound begins
constexpr size_t kRefill = media::kSampleRate * 2 / 5 * 2;   // and after a gap: one longer gap is better than many short ones
constexpr size_t kFade = 192;                                // pairs: 4 ms
constexpr Micros kWrong = kSecond / 4;                       // a clock this wrong is set, one less wrong is led to it
constexpr int kLead = 16;                                    // by one part of so many, each time the loudspeaker asks
constexpr auto kLinger = std::chrono::seconds(2);            // the loudspeaker stays open after a pause: opening it takes time

void fadeIn(float* samples, size_t frames) {
    const size_t length = std::min(kFade, frames);
    for (size_t i = 0; i < length * 2; i++) samples[i] *= static_cast<float>(i / 2) / static_cast<float>(length);
}

void fadeOut(float* samples, size_t frames) {
    const size_t length = std::min(kFade, frames);
    float* const from = samples + (frames - length) * 2;
    for (size_t i = 0; i < length * 2; i++) from[i] *= 1 - static_cast<float>(i / 2 + 1) / static_cast<float>(length);
}

}  // namespace

Player::Player(media::MediaLibrary& library, AudioOutput& output) : output_(output), mixer_(library), ring_(kRing), thread_([this] { work(); }) {}

Player::~Player() {
    {
        const std::lock_guard lock(mutex_);
        ends_ = true;
        playing_ = false;
    }
    changed_.notify_all();
    thread_.join();
    output_.stop();
}

void Player::setProject(std::shared_ptr<const timeline::Project> project) {
    const std::lock_guard lock(mutex_);
    project_ = std::move(project);
}

void Player::prepare(Micros from) { begin(from, true); }

bool Player::isReady() const {
    const std::lock_guard lock(mutex_);
    return deaf_ || (isOpen_ && filled_ >= wanted_);
}

Player::Health Player::health() const {
    const std::lock_guard lock(mutex_);
    return {media::samplesToTime(static_cast<int64_t>(filled_ / 2)), gaps_ + output_.gaps()};
}

void Player::play(Micros from) {
    {
        const std::lock_guard lock(mutex_);
        if (std::exchange(waits_, false) && from == heardTo_) {
            if (deaf_) startClock();
            return;
        }
    }
    begin(from, false);
}

void Player::begin(Micros from, bool waits) {
    {
        const std::lock_guard lock(mutex_);
        if (project_ == nullptr) return;
        waits_ = waits;
        deaf_ = false;
        gaps_ = 0;
        wanted_ = kCushion;
        run_++;
        isStale_ |= output_.isDeep() && flows_;
        readAt_ = filled_ = 0;
        flows_ = false;
        mixedTo_ = heardTo_ = clockTime_ = shown_ = from;
        clockRuns_ = false;
        playing_ = true;
    }
    changed_.notify_all();
}

void Player::pause() {
    {
        const std::lock_guard lock(mutex_);
        if (!playing_) return;
        clockTime_ = positionNow();
        clockRuns_ = false;
        waits_ = false;
        playing_ = false;
        // A deep one would go on for a while, and what it has cannot be faded.
        isStale_ |= output_.isDeep();
        closeAt_ = Clock::now() + kLinger;
    }
    changed_.notify_all();
}

Micros Player::position() const {
    const std::lock_guard lock(mutex_);
    return positionNow();
}

Micros Player::positionNow() const {
    if (!clockRuns_) return clockTime_;
    return shown_ = std::max(shown_, clockTime_ + std::max<Micros>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - clockStart_).count(), 0));
}

// ---------------------------------------------------------------- the mixing thread

bool Player::hasRoom() const { return ring_.size() - filled_ >= kBlock * 2; }

void Player::work() {
    stepForward();
    std::vector<float> block(kBlock * 2);
    std::unique_lock lock(mutex_);
    while (!ends_) {
        if (std::exchange(isStale_, false) && isOpen_) {
            closeOutput(lock);
        } else if (playing_) {
            if (!isOpen_ && !deaf_) openOutput(lock);
            else if (hasRoom()) mixBlock(lock, block);
            else changed_.wait(lock);
        } else if (isOpen_) {
            if (Clock::now() < closeAt_) {
                changed_.wait_until(lock, closeAt_);
                continue;
            }
            closeOutput(lock);
        } else {
            changed_.wait(lock);
        }
    }
}

void Player::closeOutput(std::unique_lock<std::mutex>& lock) {
    isOpen_ = false;
    lock.unlock();
    output_.stop();
    lock.lock();
}

void Player::openOutput(std::unique_lock<std::mutex>& lock) {
    const uint64_t run = run_;
    lock.unlock();
    const bool opened = output_.start([this](float* samples, size_t frames) { return take(samples, frames); });
    lock.lock();
    isOpen_ = opened;
    if (opened || !playing_ || run != run_) return;
    deaf_ = true;
    if (!waits_) startClock();
}

// Without a loudspeaker the time goes on by itself.
void Player::startClock() {
    clockStart_ = Clock::now();
    clockRuns_ = true;
}

void Player::mixBlock(std::unique_lock<std::mutex>& lock, std::vector<float>& block) {
    const std::shared_ptr<const timeline::Project> project = project_;
    const Micros time = mixedTo_;
    const uint64_t run = run_;
    lock.unlock();
    mixer_.mix(*project, time, block.data(), kBlock);
    lock.lock();
    if (run != run_ || !playing_) return;
    const size_t end = (readAt_ + filled_) % ring_.size(), first = std::min(block.size(), ring_.size() - end);
    std::copy_n(block.begin(), first, ring_.begin() + static_cast<std::ptrdiff_t>(end));
    std::copy(block.begin() + static_cast<std::ptrdiff_t>(first), block.end(), ring_.begin());
    filled_ += block.size();
    mixedTo_ += media::samplesToTime(kBlock);
}

// ---------------------------------------------------------------- the loudspeaker

// All or nothing: the loudspeaker has enough for longer than a block takes to come.
size_t Player::takeWhole(float* samples, size_t frames) {
    {
        const std::lock_guard lock(mutex_);
        if (!playing_ || waits_ || isStale_ || filled_ < std::max(flows_ ? 0 : wanted_, frames * 2)) return 0;
        copyOut(samples, frames * 2);
        if (!std::exchange(flows_, true)) fadeIn(samples, frames);
        correctClock(heardTo_ - output_.latency());
        heardTo_ += media::samplesToTime(static_cast<int64_t>(frames));
    }
    changed_.notify_one();
    return frames;
}

size_t Player::take(float* samples, size_t frames) {
    if (output_.isDeep()) return takeWhole(samples, frames);
    {
        const std::lock_guard lock(mutex_);
        const bool begins = !flows_ && playing_ && !waits_ && filled_ >= std::max(wanted_, std::min((frames + kFade) * 2, ring_.size() - kBlock * 2));
        size_t count = 0;
        if (flows_ || begins) {
            // What is not mixed yet is silence, and time does not go on in it: the picture waits as well.
            count = std::min(playing_ ? frames : std::min(frames, kFade), filled_ / 2);
            copyOut(samples, count * 2);
            if (begins) fadeIn(samples, count);
            // Enough stays to fade with, should the next block come too late.
            flows_ = playing_ && count == frames && filled_ / 2 >= kFade;
            if (playing_ && !flows_) {
                gaps_++;
                wanted_ = kRefill;
            }
            if (!flows_) fadeOut(samples, count);
        }
        if (!playing_) filled_ = 0;
        std::fill(samples + count * 2, samples + frames * 2, 0.0f);
        if (playing_) {
            if (count > 0 || clockRuns_) correctClock(heardTo_ - output_.latency());
            heardTo_ += media::samplesToTime(static_cast<int64_t>(count));
        }
    }
    changed_.notify_one();
    return frames;
}

void Player::copyOut(float* samples, size_t count) {
    const size_t first = std::min(count, ring_.size() - readAt_);
    std::copy_n(ring_.begin() + static_cast<std::ptrdiff_t>(readAt_), first, samples);
    std::copy_n(ring_.begin(), count - first, samples + first);
    readAt_ = (readAt_ + count) % ring_.size();
    filled_ -= count;
}

void Player::correctClock(Micros heard) {
    const Clock::time_point now = Clock::now();
    const Micros shown = clockRuns_ ? clockTime_ + std::chrono::duration_cast<std::chrono::microseconds>(now - clockStart_).count() : clockTime_;
    if (!clockRuns_) {
        // Starts a latency late, as the sound does.
        clockStart_ = now + std::chrono::microseconds(output_.latency());
        clockRuns_ = true;
    } else {
        // It asks for much at once and then for nothing, so a single look says little.
        const Micros off = heard - shown;
        clockTime_ += std::llabs(off) > kWrong ? off : off / kLead;
    }
}

}  // namespace kortavo::engine
