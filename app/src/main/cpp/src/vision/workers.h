#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace kortavo::vision {

// A few threads that share one piece of work after another. They wait in between instead of being made anew, as a picture
// has some two hundred pieces.
class Workers {
public:
    explicit Workers(int threads);
    ~Workers();
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    // As many as the phone has fast cores, about.
    static int usual();

    // Does part(0) to part(count - 1), in any order, and returns when all are done. The caller helps.
    void share(int count, const std::function<void(int)>& part);

private:
    void work();
    void take(std::unique_lock<std::mutex>& lock);

    std::mutex mutex_;  // of everything below
    std::condition_variable begun_, done_;
    const std::function<void(int)>* part_ = nullptr;
    int count_ = 0, next_ = 0, left_ = 0;
    bool ends_ = false;
    std::vector<std::thread> threads_;
};

}  // namespace kortavo::vision
