#pragma once

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/status.h"

namespace kortavo::media {

// A table that says which color becomes which, out of a .cube file, as programs for coloring write them.
struct Lut {
    int size = 0;             // colors along each side of the cube
    std::vector<float> rgb;   // three numbers for each color; red goes fastest, blue slowest
    std::array<float, 3> from{0, 0, 0}, to{1, 1, 1};  // the colors at its corners

    // Red, green and blue at a place in the table.
    std::array<float, 3> colorAt(int red, int green, int blue) const;
};
using LutPtr = std::shared_ptr<const Lut>;

constexpr int kLargestLut = 129;

// A file with only one curve for each color becomes a cube too.
Status readCube(std::string_view text, Lut& lut);
// Takes a moment.
Status loadLut(const std::string& path, LutPtr& lut);

}  // namespace kortavo::media
