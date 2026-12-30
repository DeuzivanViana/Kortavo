#pragma once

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

enum class SampleKind { Filter, Effect, Transition, Shape, Backdrop, Font, TextPreset, Body, Entrance, Loop };

// Small pictures that show what each entry of the catalogs does, painted by the same code as the movie, on a thread of
// their own.
class Samples {
public:
    static constexpr int kSide = 144;
    static constexpr int kMoments = 12;  // of what moves: entrances and loops

    Samples(Graphics& graphics, std::function<void()> wake);
    ~Samples();

    // The picture that filters, effects and transitions are tried on.
    void setBase(std::shared_ptr<const Pixels> base);
    // Null until it is there. `moment`, below kMoments: of an entrance the last one is when it has arrived.
    std::shared_ptr<const Pixels> get(SampleKind kind, std::string_view id, int moment = 0);

private:
    struct Key {
        SampleKind kind;
        std::string id;
        int moment = 0;
        auto operator<=>(const Key&) const = default;
    };

    struct Slot {
        std::shared_ptr<const Pixels> pixels;
        uint64_t used = 0;
    };

    void work();
    void forgetMoments();  // those not seen for the longest time, when there are many

    Graphics& graphics_;
    std::function<void()> wake_;
    std::mutex mutex_;  // of everything below
    std::condition_variable wished_;
    std::shared_ptr<const Pixels> base_;
    std::vector<Key> wishes_;
    std::map<Key, Slot> done_;
    uint64_t uses_ = 0;
    bool ends_ = false;
    std::thread thread_;
};

}  // namespace kortavo::engine
