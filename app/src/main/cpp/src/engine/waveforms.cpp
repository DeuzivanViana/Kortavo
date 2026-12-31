#include "engine/waveforms.h"

#include <algorithm>
#include <chrono>

#include "base/threads.h"

namespace kortavo::engine {
namespace {

using audio::Waveform;

constexpr Micros kLongest = 24 * 3600 * kSecond;  // of a file; what is behind it is not drawn
constexpr int kMostFailures = 3;                  // one after the other, until the movie was played again
constexpr auto kPause = std::chrono::milliseconds(300);  // after a failure: another app may give its decoder back

size_t piecesOf(const timeline::Asset& asset) {
    const Micros duration = std::clamp<Micros>(asset.duration, 0, kLongest);
    return static_cast<size_t>((duration + Waveform::kPieceLength - 1) / Waveform::kPieceLength);
}

}  // namespace

Waveforms::Waveforms(media::MediaLibrary& library, PreviewCache& cache, const std::function<void()>& wake)
    : library_(library), cache_(cache), wake_(wake), thread_([this] { run(); }) {}

Waveforms::~Waveforms() {
    {
        const std::lock_guard lock(mutex_);
        ending_.cancel();
    }
    wished_.notify_all();
    thread_.join();
}

std::shared_ptr<const Waveform> Waveforms::waveform(const timeline::Asset& asset, Micros from, Micros to) {
    std::shared_ptr<const Waveform> waveform;
    bool isMissing = false;
    {
        const std::lock_guard lock(mutex_);
        const auto [place, isNew] = known_.try_emplace(asset.id);
        Known& known = place->second;
        if (isNew) {
            known.asset = asset;
            known.asked.resize(piecesOf(asset));
            known.waveform = std::make_shared<const Waveform>(Waveform{std::vector<std::shared_ptr<const Waveform::Piece>>(known.asked.size())});
        }
        waveform = known.waveform;
        ask_++;
        const auto count = static_cast<Micros>(known.asked.size());
        const Micros last = std::min(to / Waveform::kPieceLength, count - 1);
        for (Micros i = std::max<Micros>(from / Waveform::kPieceLength, 0); i <= last; i++) {
            const auto index = static_cast<size_t>(i);
            if (waveform->pieces[index]) continue;
            known.asked[index] = ask_;
            isMissing = true;
        }
    }
    if (isMissing) wished_.notify_all();
    return waveform;
}

void Waveforms::allow(PreviewWork work) {
    {
        const std::lock_guard lock(mutex_);
        if (work == work_) return;
        if (work_ == PreviewWork::None) {
            for (auto& [id, known] : known_) known.failures = 0;
        }
        work_ = work;
        ending_.hold(work == PreviewWork::None && !ending_.cancelled());
    }
    wished_.notify_all();
}

Waveforms::Known* Waveforms::toRestore() {
    const auto found = std::find_if(known_.begin(), known_.end(), [](const auto& entry) { return !entry.second.restored; });
    return found == known_.end() ? nullptr : &found->second;
}

std::optional<Waveforms::Piece> Waveforms::toMake(timeline::AssetId open) const {
    if (work_ == PreviewWork::None) return std::nullopt;
    std::optional<Piece> best;
    uint64_t latest = 0;
    bool isOpen = false;
    for (const auto& [id, known] : known_) {
        if (known.failures >= kMostFailures) continue;
        for (size_t i = 0; i < known.asked.size(); i++) {
            if (known.waveform->pieces[i]) continue;
            const uint64_t asked = known.asked[i];
            if (asked == 0 && work_ != PreviewWork::All) continue;
            // The first one of those asked for last; of those nobody asked for, one of the open file.
            const bool isBetter = !best || asked > latest || (asked == 0 && latest == 0 && id == open && !isOpen);
            if (!isBetter) continue;
            best = Piece{id, i};
            latest = asked;
            isOpen = id == open;
        }
    }
    return best;
}

void Waveforms::restore(std::unique_lock<std::mutex>& lock, Known& known) {
    known.restored = true;
    Waveform waveform = *known.waveform;
    lock.unlock();
    cache_.restore(known.asset, waveform);  // the asset never changes
    lock.lock();
    known.waveform = std::make_shared<const Waveform>(std::move(waveform));
    lock.unlock();
    if (wake_) wake_();
    lock.lock();
}

void Waveforms::run() {
    stepBack();
    std::unique_ptr<media::AudioReader> reader;  // stays open from one piece to the next
    Piece next{};                                // the one it would read without a seek
    std::unique_lock lock(mutex_);
    while (!ending_.cancelled()) {
        if (Known* const known = toRestore()) {
            restore(lock, *known);
            continue;
        }
        const std::optional<Piece> wish = toMake(next.asset);
        if (!wish) {
            if (reader) {  // gives the decoder back
                lock.unlock();
                reader.reset();
                lock.lock();
                continue;
            }
            wished_.wait(lock);
            continue;
        }
        Known& known = known_.at(wish->asset);
        lock.unlock();

        if (!reader || next.asset != wish->asset) {
            reader.reset();
            reader = library_.openAudio(known.asset.path);
            if (reader && wish->index > 0) reader->seek(static_cast<Micros>(wish->index) * Waveform::kPieceLength);
        } else if (next.index != wish->index) {
            reader->seek(static_cast<Micros>(wish->index) * Waveform::kPieceLength);
        }
        next = {wish->asset, wish->index + 1};
        const std::optional<Waveform::Piece> piece = reader ? audio::waveformPiece(*reader, ending_) : std::nullopt;
        if (piece) cache_.add(known.asset, wish->index, *piece);
        else reader.reset();

        lock.lock();
        if (ending_.cancelled()) return;
        if (!piece) {
            known.failures++;
            wished_.wait_for(lock, kPause, [this] { return ending_.cancelled(); });
            continue;
        }
        known.failures = 0;
        auto waveform = std::make_shared<Waveform>(*known.waveform);
        waveform->pieces[wish->index] = std::make_shared<const Waveform::Piece>(*piece);
        known.waveform = std::move(waveform);
        const bool isSeen = known.asked[wish->index] != 0;
        lock.unlock();
        if (isSeen && wake_) wake_();
        lock.lock();
    }
}

}  // namespace kortavo::engine
