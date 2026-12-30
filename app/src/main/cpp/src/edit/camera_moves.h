#pragma once

#include <span>
#include <string_view>

#include "timeline/clip.h"

namespace kortavo::edit {

// A way for the camera to go, as keyframes the user can then change. A new one is a line in camera_moves.cpp.
struct CameraMove {
    std::string_view label;
    // Numbers it does not touch stay as they are.
    void (*apply)(timeline::CameraContent& camera, Micros duration);
};

std::span<const CameraMove> cameraMoves();

}  // namespace kortavo::edit
