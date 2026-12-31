#pragma once

#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "audio/analysis.h"
#include "engine/preview_cache.h"
#include "engine/preview_work.h"
#include "media/media_library.h"
#include "timeline/project.h"

namespace kortavo::engine {

// How loud the sounds on the timeline are. A thread makes them piece by piece: what the screen shows now first, and the
// rest when nobody touches it. What was made once is kept in the folder.
class Waveforms {
public:
    // `wake` is called from the thread when there is something new to see. All of them must outlive this.
    Waveforms(media::MediaLibrary& library, PreviewCache& cache, const std::function<void()>& wake);
    ~Waveforms();

    // What there is of it so far, never null. The times say what is on the screen.
    std::shared_ptr<const audio::Waveform> waveform(const timeline::Asset& asset, Micros from, Micros to);

    void allow(PreviewWork work);

private:
    struct Known {
        timeline::Asset asset;
        std::shared_ptr<const audio::Waveform> waveform;  // replaced, never changed: the screen may be reading it
        std::vector<uint64_t> asked;                      // of each piece, when last; 0 for never
        bool restored = false;                            // from the folder
        int failures = 0;                                 // since it last worked
    };
    struct Piece {
        timeline::AssetId asset;
        size_t index;
    };

    void run();
    void restore(std::unique_lock<std::mutex>& lock, Known& known);
    Known* toRestore();
    // Prefers to go on in the file `open`.
    std::optional<Piece> toMake(timeline::AssetId open) const;

    media::MediaLibrary& library_;
    PreviewCache& cache_;
    const std::function<void()>& wake_;
    Progress ending_;  // cancelled when the thread must stop, held while no decoder may be used

    std::mutex mutex_;  // of everything below
    std::condition_variable wished_;
    std::map<timeline::AssetId, Known> known_;  // none is ever taken out
    PreviewWork work_ = PreviewWork::All;
    uint64_t ask_ = 0;
    std::thread thread_;
};

}  // namespace kortavo::engine
