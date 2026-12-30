#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace kortavo::platform {

// The file of a font that comes with the program, in memory; empty for one of the system. By the ids of render::fonts().
std::span<const std::byte> ownFont(std::string_view id);

}  // namespace kortavo::platform
