#pragma once

#include "timeline/target.h"

namespace kortavo::render {

struct Layer;

// How the picture of a video lies on the canvas: moved, turned, enlarged, mirrored. Both are measured in heights from the
// middle.
struct Ground {
    float x = 0, y = 0;                    // of the middle of the picture
    float xx = 1, xy = 0, yx = 0, yy = 1;  // where a step across goes, and one down

    timeline::Spot placed(const timeline::Spot& inPicture) const;
    // The way back, of a place.
    timeline::Carry::Place inPicture(float x, float y) const;
    float size() const;  // of the picture on the canvas, when it is not cropped
};
// `aspect`: width by height of the whole picture.
Ground groundOf(const Layer& video, float aspect);

// At a moment of the file. It does not go on between two pictures of the file: what is pinned would slide on it.
timeline::Spot spotAt(const timeline::TargetPath& path, Micros time, float calm);

}  // namespace kortavo::render
