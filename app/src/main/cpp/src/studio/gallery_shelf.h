#pragma once

#include <array>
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

#include "studio/gallery.h"

namespace kortavo::studio {

// What the screen shows of the gallery: the list and the small pictures of those that are looked at, brought by threads of
// its own. They begin when somebody looks for the first time.
class GalleryShelf {
public:
    using Items = std::vector<GalleryItem>;
    static constexpr int kSide = 224;

    // Without a gallery it is empty for good.
    GalleryShelf(Gallery* gallery, std::function<void()> wake) : gallery_(gallery), wake_(std::move(wake)) {}
    ~GalleryShelf();
    GalleryShelf(const GalleryShelf&) = delete;
    GalleryShelf& operator=(const GalleryShelf&) = delete;

    bool exists() const { return gallery_ != nullptr; }
    GalleryAccess access();
    void ask();
    // Null until the first list is there. The same object until something has changed.
    std::shared_ptr<const Items> items();
    // Null until it is there, and for good when there is none.
    std::shared_ptr<const Pixels> picture(const GalleryItem& item);

    // The user was away, and there may be new ones.
    void refresh();
    void forgetUnseen();
    void forgetAll();

private:
    using Clock = std::chrono::steady_clock;
    struct Slot {
        GalleryItem item;
        std::shared_ptr<const Pixels> pixels;
        Clock::time_point used{};
        bool isWaiting = true;
    };

    void start();
    void work();
    std::optional<GalleryItem> nextWish();
    void forgetOld(size_t most);

    Gallery* const gallery_;
    std::function<void()> wake_;
    GalleryAccess access_ = GalleryAccess::None;  // these two belong to the thread of the screen
    Clock::time_point askedAt_{};

    std::mutex mutex_;  // of everything below
    std::condition_variable wished_;
    std::shared_ptr<const Items> items_;
    std::map<std::string, Slot> slots_;
    bool isStale_ = true, wantsList_ = false, ends_ = false;
    std::array<std::thread, 2> threads_;
};

}  // namespace kortavo::studio
