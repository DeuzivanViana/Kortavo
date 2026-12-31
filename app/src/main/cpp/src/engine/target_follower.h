#pragma once

#include <memory>

#include "engine/motion_finder.h"
#include "timeline/target.h"

namespace kortavo::engine {

// A box in a picture, from its middle, in heights of the picture.
struct Area {
    float x = 0, y = 0, width = 0.2f, height = 0.2f;
};

// Follows what is in a box from picture to picture, whatever it is. Small spots inside of the box are followed one by one,
// and most of them say how all of it moved, turned and grew. How it looked, at first and at times when it was surely there,
// tells when that went wrong; then it is looked for around, further and further, until it is there again.
class TargetFollower {
public:
    TargetFollower(const GrayPicture& first, const Area& area);
    ~TargetFollower();

    // False when the box holds nothing to go by, such as a wall.
    bool canFollow() const;
    // The picture after the last one, or the one before it: only the order counts.
    timeline::Spot next(const GrayPicture& picture);

private:
    struct State;
    std::unique_ptr<State> state_;
};

// Follows what is in `area` of the picture at `at`, back to `from` and on to `to`, on the thread that calls it. Moments
// are those of the file.
Status followTarget(const timeline::Asset& asset, const Area& area, Micros at, Micros from, Micros to, media::MediaLibrary& library, Graphics& graphics, Progress& progress, timeline::TargetPath& path);

}  // namespace kortavo::engine
