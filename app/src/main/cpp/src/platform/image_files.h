#pragma once

#include <string>
#include <string_view>

#include "base/pixels.h"
#include "base/status.h"
#include "media/frame.h"

namespace kortavo::platform {

// A photo, upright, no larger than a movie needs. Null when it cannot be read.
media::FramePtr loadImage(const std::string& path);
media::FramePtr decodeImage(std::string_view file, int longest);
Status savePng(const Pixels& pixels, const std::string& path);

}  // namespace kortavo::platform
