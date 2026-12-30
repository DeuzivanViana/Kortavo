#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "engine/devices.h"

namespace kortavo::engine {

enum class SampleKind { Filter, Effect, Transition, Shape, Backdrop, Font, TextPreset, Body, Entrance, Loop, Spoken };
// Whether a picture that stands still would not show what it is.
constexpr bool isFilm(SampleKind kind) { return kind == SampleKind::Entrance || kind == SampleKind::Loop || kind == SampleKind::TextPreset || kind == SampleKind::Spoken; }

// Small pictures that show what each entry of the catalogs does, painted by the same code as the movie, on a thread of
// their own.
class Samples {
public:
    static constexpr int kSide = 144;
    static constexpr int kMoments = 14;  // of what moves: entrances and loops

    Samples(Graphics& graphics, std::function<void()> wake);
    ~Samples();

    // The picture that filters, effects and transitions are tried on.
    void setBase(std::shared_ptr<const Pixels> base);
    // Null until it is there.
    std::shared_ptr<const Pixels> get(SampleKind kind, std::string_view id);
    // Of what moves, all kMoments pictures or none, so that nothing flickers. Of an entrance, the last one is when it has
    // arrived.
    using Film = std::vector<std::shared_ptr<const Pixels>>;
    std::shared_ptr<const Film> film(SampleKind kind, std::string_view id);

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
    Key nextWish();       // what is on the screen now goes first
    void forgetFilms();   // those not seen for a while, when there are many

    Graphics& graphics_;
    std::function<void()> wake_;
    std::mutex mutex_;  // of everything below
    std::condition_variable wished_;
    std::shared_ptr<const Pixels> base_;
    std::vector<Key> wishes_;
    std::map<Key, Slot> done_;
    std::atomic<bool> ends_ = false;
    std::thread thread_;
};

}  // namespace kortavo::engine
