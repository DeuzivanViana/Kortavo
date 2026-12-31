// Opens what the deflate method packed, as in ZIP files (RFC 1951).
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace kortavo {

// Nothing when it is damaged, or is not exactly `size` bytes long when opened.
std::optional<std::string> inflated(std::string_view packed, size_t size);

}  // namespace kortavo
