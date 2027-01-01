#pragma once

#include <algorithm>
#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kortavo::engine {

// What was made of files that are seen, such as 3D models and LUTs: each is read once, on a thread of its own.
template <typename What>
class FileShelf {
public:
    using Ptr = std::shared_ptr<const What>;
    using Load = std::function<Ptr(const std::string& path)>;  // null when it cannot be read

    // `wake` is called from the threads when one has arrived.
    explicit FileShelf(Load load, std::function<void()> wake = {}) : load_(std::move(load)), wake_(std::move(wake)) {}

    // Begins to read those that are new, and forgets all others.
    void keepOnly(const std::vector<std::string>& paths) {
        // One that is still being read stays: letting go of it would wait for its end.
        std::erase_if(files_, [&](const auto& entry) { return isThere(entry.second) && std::find(paths.begin(), paths.end(), entry.first) == paths.end(); });
        for (const std::string& path : paths) bring(path);
    }
    // Null while it is not there yet, or when it cannot be read.
    Ptr find(const std::string& path) const {
        const auto found = files_.find(path);
        return found != files_.end() && isThere(found->second) ? found->second.get() : nullptr;
    }
    // The same, but waits.
    Ptr wait(const std::string& path) { return bring(path).get(); }
    bool settled() const {
        return std::all_of(files_.begin(), files_.end(), [](const auto& entry) { return isThere(entry.second); });
    }

private:
    using Coming = std::shared_future<Ptr>;

    static bool isThere(const Coming& coming) { return coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

    Coming& bring(const std::string& path) {
        const auto [slot, isNew] = files_.try_emplace(path);
        if (isNew) {
            slot->second = std::async(std::launch::async, [load = load_, wake = wake_, path] {
                Ptr file;
                try {
                    file = load(path);
                } catch (const std::exception&) {
                    // Too large for the memory: then it is one that cannot be read. Kept, it would end the program where it is asked for.
                }
                if (wake) wake();
                return file;
            }).share();
        }
        return slot->second;
    }

    Load load_;
    std::function<void()> wake_;
    std::map<std::string, Coming> files_;
};

}  // namespace kortavo::engine
