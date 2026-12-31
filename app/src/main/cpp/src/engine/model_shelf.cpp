#include "engine/model_shelf.h"

#include <algorithm>
#include <chrono>

namespace kortavo::engine {
namespace {

bool isThere(const std::shared_future<media::ModelPtr>& coming) { return coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

}  // namespace

ModelShelf::Coming& ModelShelf::bring(const std::string& path) {
    const auto [slot, isNew] = models_.try_emplace(path);
    if (isNew) {
        slot->second = std::async(std::launch::async, [&library = library_, wake = wake_, path] {
            media::ModelPtr model;
            (void)media::loadModel(library, path, model);
            if (wake) wake();
            return model;
        }).share();
    }
    return slot->second;
}

void ModelShelf::keepOnly(const std::vector<std::string>& paths) {
    // One that is still being read stays: letting go of it would wait for its end.
    std::erase_if(models_, [&](const auto& entry) { return isThere(entry.second) && std::find(paths.begin(), paths.end(), entry.first) == paths.end(); });
    for (const std::string& path : paths) bring(path);
}

media::ModelPtr ModelShelf::find(const std::string& path) const {
    const auto found = models_.find(path);
    return found != models_.end() && isThere(found->second) ? found->second.get() : nullptr;
}

media::ModelPtr ModelShelf::wait(const std::string& path) { return bring(path).get(); }

bool ModelShelf::settled() const {
    return std::all_of(models_.begin(), models_.end(), [](const auto& entry) { return isThere(entry.second); });
}

}  // namespace kortavo::engine
