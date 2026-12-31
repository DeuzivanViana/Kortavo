#pragma once

#include <string>

#include "base/progress.h"
#include "storage/project_store.h"

namespace kortavo::storage {

// Puts a copy of a project into another store, such as that of the templates, with the files it uses and nothing that can be
// made again. Nothing stays when it fails.
Status copyProject(const ProjectStore& from, const std::string& id, ProjectStore& to, const std::string& name, Progress& progress, std::string& copy);

}  // namespace kortavo::storage
