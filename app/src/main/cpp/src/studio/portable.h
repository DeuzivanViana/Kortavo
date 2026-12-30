#pragma once

#include <functional>
#include <string>

#include "studio/tools.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Puts a project with all its files into one, for another device, and gives its path. The one made before goes.
void packProject(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&, const std::string& path)> done);
// Adds the project in a file the user chose, and gives its id.
void openPackage(Tools& tools, Worker& worker, const PickedFile& file, std::function<void(const Status&, const std::string& id)> done);

}  // namespace kortavo::studio
