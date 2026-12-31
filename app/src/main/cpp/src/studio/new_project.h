#pragma once

#include <string>

#include "studio/tools.h"
#include "timeline/project.h"

namespace kortavo::studio {

// An empty project on the phone, with the next free number for a name.
Status newProject(Tools& tools, const timeline::Canvas& canvas, std::string& id);

}  // namespace kortavo::studio
