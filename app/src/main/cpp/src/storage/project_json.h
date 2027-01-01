#pragma once

#include <string>
#include <string_view>

#include "base/status.h"
#include "storage/backdrop_styles.h"
#include "timeline/project.h"

namespace kortavo::storage {

constexpr int kProjectVersion = 2;

// Projects as JSON. Files of older versions open: what is missing gets its default. Those of newer ones are refused, so that
// nothing of them is lost. What makes no sense is refused or left out, since files can come from anywhere.
std::string toJson(const timeline::Project& project);
Status fromJson(std::string_view json, timeline::Project& project);
// The name in a project file, also in one that is refused. Empty: it has none, or is damaged.
std::string nameIn(std::string_view json);

// The backgrounds the user keeps, written as those in projects are.
std::string toJson(const BackdropShelf& shelf);
Status fromJson(std::string_view json, BackdropShelf& shelf);

}  // namespace kortavo::storage
