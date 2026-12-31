#pragma once

#include "media/frame.h"
#include "media/lut.h"
#include "media/matte_file.h"
#include "media/model.h"
#include "timeline/clip.h"

namespace kortavo::media {

// Gives whoever draws a frame the pictures it is made of. Each clip has its own place in its file, so it says which.
class FrameProvider {
public:
    virtual ~FrameProvider() = default;
    // Null when there is none, or none yet: the layer is then left out.
    virtual FramePtr frame(timeline::ClipId clip, timeline::AssetId asset, Micros time) = 0;
    // The same with the picture after it, for who makes up one between them. The second may be missing.
    virtual FramePair pair(timeline::ClipId clip, timeline::AssetId asset, Micros time) { return {frame(clip, asset, time), nullptr}; }
    // The body in a 3D file; null in the same cases.
    virtual ModelPtr model(timeline::AssetId) { return nullptr; }
    // The colors in a LUT; null in the same cases, and then the colors stay.
    virtual LutPtr lut(timeline::AssetId) { return nullptr; }
    // The matte of a picture, by its file and the time of the picture; null in the same cases.
    virtual MattePtr matte(const std::string& path, Micros time) {
        (void)path, (void)time;
        return nullptr;
    }
};

}  // namespace kortavo::media
