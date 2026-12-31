#include "vision/workers.h"

#include <algorithm>

namespace kortavo::vision {

int Workers::usual() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4); }

Workers::Workers(int threads) {
    for (int i = 1; i < threads; i++) threads_.emplace_back([this] { work(); });
}

Workers::~Workers() {
    {
        const std::lock_guard lock(mutex_);
        ends_ = true;
    }
    begun_.notify_all();
    for (std::thread& thread : threads_) thread.join();
}

void Workers::share(int count, const std::function<void(int)>& part) {
    if (count <= 0) return;
    if (threads_.empty() || count == 1) {
        for (int i = 0; i < count; i++) part(i);
        return;
    }
    std::unique_lock lock(mutex_);
    part_ = &part;
    count_ = left_ = count;
    next_ = 0;
    begun_.notify_all();
    take(lock);
    done_.wait(lock, [this] { return left_ == 0; });
    part_ = nullptr;
}

void Workers::take(std::unique_lock<std::mutex>& lock) {
    while (next_ < count_) {
        const int mine = next_++;
        lock.unlock();
        (*part_)(mine);
        lock.lock();
        if (--left_ == 0) done_.notify_one();
    }
}

void Workers::work() {
    std::unique_lock lock(mutex_);
    for (;;) {
        begun_.wait(lock, [this] { return ends_ || next_ < count_; });
        if (ends_) return;
        take(lock);
    }
}

}  // namespace kortavo::vision
