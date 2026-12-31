#include "engine/exact_frames.h"

#include <algorithm>

namespace kortavo::engine {

media::FramePair ExactFrames::read(timeline::ClipId clip, timeline::AssetId id, Micros time, bool both) {
    const timeline::Asset* asset = project_.asset(id);
    if (asset == nullptr) return {};
    if (asset->kind == timeline::AssetKind::Image) {
        const auto [image, isNew] = images_.try_emplace(id);
        if (isNew) image->second = library_.loadImage(asset->path);
        return {image->second, nullptr};
    }
    std::optional<media::FramePairs>& reader = readers_[clip];
    // Once more with another decoder when one fails: a movie must not have a hole for that.
    for (int i = 0; i < 2; i++) {
        if (!reader) {
            if (auto opened = library_.openVideo(asset->path)) reader.emplace(std::move(opened));
        }
        if (!reader) break;
        if (media::FramePair frames = near_ ? media::FramePair{reader->near(time), nullptr} : reader->at(time, both); frames.before) return frames;
        reader.reset();
    }
    missed_ = true;
    return {};
}

media::ModelPtr ExactFrames::model(timeline::AssetId id) {
    const timeline::Asset* asset = project_.asset(id);
    media::ModelPtr model = asset == nullptr ? nullptr : models_.wait(asset->path);
    missed_ |= model == nullptr;
    return model;
}

media::LutPtr ExactFrames::lut(timeline::AssetId id) {
    const timeline::Asset* asset = project_.asset(id);
    return asset == nullptr ? nullptr : luts_.wait(asset->path);
}

void ExactFrames::keepOnly(const render::FramePlan& plan) {
    const std::vector<render::NeededFrame> needed = render::neededFrames(plan);
    std::erase_if(readers_, [&](const auto& reader) {
        return std::none_of(needed.begin(), needed.end(), [&](const render::NeededFrame& frame) { return frame.clip == reader.first; });
    });
}

}  // namespace kortavo::engine
