#pragma once

#include <string>
#include <string_view>

#include "base/status.h"

namespace kortavo {

// Looks whether these bytes are a font that can draw letters, TrueType or OpenType, and reads what it is called, such as
// "Lobster" or "Poppins SemiBold". Trusts nothing in it.
Status readFontName(std::string_view file, std::string& name);

}  // namespace kortavo
