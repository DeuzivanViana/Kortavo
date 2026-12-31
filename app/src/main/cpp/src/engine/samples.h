#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "engine/devices.h"

namespace kortavo::engine {

enum class SampleKind { Filter, Effect, Transition, Shape, Backdrop, OwnBackdrop, Pattern, Warp, Font, TextPreset, Body, Entrance, Loop, Spoken };
// Those of backdrops never end where they began: whoever shows them goes back the way they came.
// Whether a picture that stands still would not show what it is.
constexpr bool isBackdrop(SampleKind kind) { return kind == SampleKind::Backdrop || kind == SampleKind::OwnBackdrop || kind == SampleKind::Pattern || kind == SampleKind::Warp; }
constexpr bool isFilm(SampleKind kind) { return kind == SampleKind::Entrance || kind == SampleKind::Loop || kind == SampleKind::TextPreset || kind == SampleKind::Spoken || isBackdrop(kind); }

// Small pictures that show what each entry of the catalogs does, painted by the same code as the movie, on a thread of
// their own.
class Samples {
public:
    static constexpr int kSide = 144;
    static constexpr int kMoments = 14;  // of what moves: entrances and loops

    Samples(Graphics& graphics, std::function<void()> wake);
    ~Samples();

    // The picture that filters, effects and transitions are tried on. Null: a gradient takes its place.
    void setBase(std::shared_ptr<const Pixels> base);
    // What the ids of the backgrounds that the user keeps stand for. One id always stands for the same.
    using Backdrops = std::map<std::string, timeline::BackdropContent>;
    void setOwnBackdrops(Backdrops backdrops);
    // Null until it is there.
    std::shared_ptr<const Pixels> get(SampleKind kind, std::string_view id);
    // Of what moves, all kMoments pictures, so that nothing flickers. Of an entrance, the last one is when it has arrived.
    // While a movie plays, that last one comes first and alone: the others take a while.
    using Film = std::vector<std::shared_ptr<const Pixels>>;
    std::shared_ptr<const Film> film(SampleKind kind, std::string_view id);

    // While a movie plays: one small picture at a time, with rests between them that leave the phone to the movie.
    void setGentle(bool gentle);
    // Lets go of those that are not on the screen.
    void forgetUnseen();
    // Lets go of all of them. What is looked at is made again.
    void forgetAll();

private:
    struct Key {
        SampleKind kind;
        std::string id;
        auto operator<=>(const Key&) const = default;
    };

    using Clock = std::chrono::steady_clock;
    struct Slot {
        std::shared_ptr<const Film> film;  // of one picture for what stands still
        Clock::time_point used{};
    };

    void work();
    void rest(std::unique_lock<std::mutex>& lock, Clock::duration worked);  // when gentle
    // What is on the screen now, those with nothing to show first, then the latest. Those that were scrolled away before their turn are dropped.
    std::optional<Key> nextWish();
    void forgetOld(bool all);  // those not seen for a while: when there are many, or all of them

    Graphics& graphics_;
    std::function<void()> wake_;
    std::mutex mutex_;  // of everything below
    std::condition_variable wished_;
    std::shared_ptr<const Pixels> base_;
    std::shared_ptr<const Backdrops> own_ = std::make_shared<Backdrops>();
    std::vector<Key> wishes_;
    std::map<Key, Slot> done_;
    bool gentle_ = false;
    std::atomic<bool> ends_ = false;
    std::thread thread_;
};

}  // namespace kortavo::engine
