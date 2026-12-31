#pragma once

#include "media/frame.h"
#include "media/lut.h"
#include "media/model.h"
#include "timeline/clip.h"

namespace kortavo::media {

// Gives whoever draws a frame the pictures it is made of. Each clip has its own place in its file, so it says which.
class FrameProvider {
public:
    virtual ~FrameProvider() = default;
    // Null when there is none, or none yet: the layer is then left out.
    virtual FramePtr frame(timeline::ClipId clip, timeline::AssetId asset, Micros time) = 0;
    // The body in a 3D file; null in the same cases.
    virtual ModelPtr model(timeline::AssetId) { return nullptr; }
    // The colors in a LUT; null in the same cases, and then the colors stay.
    virtual LutPtr lut(timeline::AssetId) { return nullptr; }
};

}  // namespace kortavo::media
