#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include "media/media_library.h"

namespace kortavo::media {

// Reads a video for who may want the picture after the one of a moment too. A decoder that has gone on to that one would
// have to begin anew to go back by one, so both stay here for as long as the moments lie between them.
class FramePairs {
public:
    explicit FramePairs(std::unique_ptr<VideoReader> reader) : reader_(std::move(reader)) {}

    // The picture at `time`, and with `both` the one after it when there is one. With `patience` as VideoReader::frameBy().
    // Empty when the decoder has failed.
    FramePair at(Micros time, bool both, std::optional<std::chrono::milliseconds> patience, bool& there);
    FramePair at(Micros time, bool both) {
        bool there = false;
        return at(time, both, std::nullopt, there);
    }
    // As VideoReader::frameNear().
    FramePtr near(Micros time);

private:
    bool holds(Micros time, bool both) const;

    std::unique_ptr<VideoReader> reader_;
    FramePair held_;
    Micros askedFor_ = 0;  // when the first one came: files may begin late
    bool isLast_ = false;  // none comes after it
};

}  // namespace kortavo::media
