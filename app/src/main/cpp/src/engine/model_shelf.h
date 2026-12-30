#pragma once

#include <functional>
#include <future>
#include <map>
#include <string>
#include <vector>

#include "media/media_library.h"
#include "media/model.h"

namespace kortavo::engine {

// The 3D files that are seen, each read once, on threads of their own.
class ModelShelf {
public:
    // `wake` is called from the threads when one has arrived.
    explicit ModelShelf(media::MediaLibrary& library, std::function<void()> wake = {}) : library_(library), wake_(std::move(wake)) {}

    // Begins to read those that are new, and forgets all others.
    void keepOnly(const std::vector<std::string>& paths);
    // Null while it is not there yet, or when it cannot be read.
    media::ModelPtr find(const std::string& path) const;
    // The same, but waits.
    media::ModelPtr wait(const std::string& path);
    bool settled() const;

private:
    using Coming = std::shared_future<media::ModelPtr>;

    Coming& bring(const std::string& path);

    media::MediaLibrary& library_;
    std::function<void()> wake_;
    std::map<std::string, Coming> models_;
};

}  // namespace kortavo::engine
