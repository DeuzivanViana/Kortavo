#include "studio/gallery_shelf.h"

#include <algorithm>

#include "base/threads.h"

namespace kortavo::studio {
namespace {

constexpr auto kAsksAgain = std::chrono::milliseconds(500);  // how old the answer about the access may be
constexpr auto kSeen = std::chrono::milliseconds(1500);      // since when a picture is no longer on the screen
constexpr size_t kMostPictures = 160;                        // 32 MB

}  // namespace

GalleryShelf::~GalleryShelf() {
    {
        const std::lock_guard lock(mutex_);
        ends_ = true;
    }
    wished_.notify_all();
    for (std::thread& thread : threads_) {
        if (thread.joinable()) thread.join();
    }
}

GalleryAccess GalleryShelf::access() {
    const Clock::time_point now = Clock::now();
    if (gallery_ == nullptr || (askedAt_ != Clock::time_point{} && now - askedAt_ < kAsksAgain)) return access_;
    askedAt_ = now;
    if (const GalleryAccess access = gallery_->access(); access != access_) {
        access_ = access;
        const std::lock_guard lock(mutex_);
        isStale_ = true;
        if (access == GalleryAccess::None) items_ = nullptr;
    }
    return access_;
}

void GalleryShelf::ask() {
    if (gallery_ != nullptr) gallery_->ask();
}

std::shared_ptr<const GalleryShelf::Items> GalleryShelf::items() {
    if (access() == GalleryAccess::None) return nullptr;
    start();
    const std::lock_guard lock(mutex_);
    if (isStale_) {
        isStale_ = false;
        wantsList_ = true;
        wished_.notify_one();
    }
    return items_;
}

std::shared_ptr<const Pixels> GalleryShelf::picture(const GalleryItem& item) {
    if (gallery_ == nullptr) return nullptr;
    start();
    const std::lock_guard lock(mutex_);
    const auto [slot, isNew] = slots_.try_emplace(item.source, Slot{.item = item, .pixels = nullptr});
    slot->second.used = Clock::now();
    if (isNew) {
        wished_.notify_one();
        forgetOld(kMostPictures);
    }
    return slot->second.pixels;
}

void GalleryShelf::refresh() {
    const std::lock_guard lock(mutex_);
    isStale_ = true;
    askedAt_ = {};
}

void GalleryShelf::forgetUnseen() {
    const std::lock_guard lock(mutex_);
    forgetOld(0);
}

void GalleryShelf::forgetAll() {
    const std::lock_guard lock(mutex_);
    slots_.clear();
}

// Never one that is on the screen.
void GalleryShelf::forgetOld(size_t most) {
    if (slots_.size() <= most) return;
    std::vector<std::map<std::string, Slot>::iterator> unseen;
    const Clock::time_point lately = Clock::now() - kSeen;
    for (auto slot = slots_.begin(); slot != slots_.end(); ++slot) {
        if (slot->second.used < lately) unseen.push_back(slot);
    }
    std::sort(unseen.begin(), unseen.end(), [](const auto& a, const auto& b) { return a->second.used < b->second.used; });
    for (size_t i = 0; i < unseen.size() && slots_.size() > most; i++) slots_.erase(unseen[i]);
}

// ---------------------------------------------------------------- the threads

void GalleryShelf::start() {
    if (threads_.front().joinable()) return;
    for (std::thread& thread : threads_) thread = std::thread([this] { work(); });
}

// The one seen last. Those that were scrolled away before their turn are dropped, and asked for again when they come back.
std::optional<GalleryItem> GalleryShelf::nextWish() {
    Clock::time_point latest{};
    for (const auto& [source, slot] : slots_) latest = std::max(latest, slot.used);
    std::erase_if(slots_, [latest](const auto& entry) { return entry.second.isWaiting && latest - entry.second.used > kSeen; });
    Slot* next = nullptr;
    for (auto& [source, slot] : slots_) {
        if (slot.isWaiting && (next == nullptr || slot.used > next->used)) next = &slot;
    }
    if (next == nullptr) return std::nullopt;
    next->isWaiting = false;
    return next->item;
}

void GalleryShelf::work() {
    stepBack();
    std::unique_lock lock(mutex_);
    while (true) {
        std::optional<GalleryItem> wish;
        wished_.wait(lock, [&] { return ends_ || wantsList_ || (wish = nextWish()).has_value(); });
        if (ends_) return;
        if (wantsList_) {
            wantsList_ = false;
            lock.unlock();
            Items found = gallery_->list();
            lock.lock();
            if (!items_ || *items_ != found) items_ = std::make_shared<const Items>(std::move(found));
        } else {
            lock.unlock();
            Pixels pixels = gallery_->picture(*wish, kSide);
            lock.lock();
            const auto slot = slots_.find(wish->source);
            if (slot != slots_.end() && !pixels.empty()) slot->second.pixels = std::make_shared<const Pixels>(std::move(pixels));
        }
        lock.unlock();
        if (wake_) wake_();
        lock.lock();
    }
}

}  // namespace kortavo::studio
