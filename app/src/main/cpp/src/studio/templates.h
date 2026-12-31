#pragma once

#include <functional>
#include <string>

#include "studio/tools.h"
#include "studio/worker.h"

namespace kortavo::studio {

// A template is a copy of a project in a store of its own, Tools::templates.

// Keeps the project as it was saved last.
void saveAsTemplate(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&)> done);
// Makes a project of a template and gives its id.
void beginWithTemplate(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&, const std::string& project)> done);

}  // namespace kortavo::studio
