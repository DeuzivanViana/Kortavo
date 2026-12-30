#pragma once

#include <string>

#include "timeline/project.h"

namespace kortavo::ui {

// What a clip is called where it is shown without its picture.
std::string nameOf(const timeline::Project& project, const timeline::Clip& clip);

}  // namespace kortavo::ui
