#include "studio/new_project.h"

#include <algorithm>

namespace kortavo::studio {

Status newProject(Tools& tools, const timeline::Canvas& canvas, std::string& id) {
    const std::vector<storage::ProjectSummary> all = tools.store.list();
    const auto isTaken = [&all](const std::string& name) { return std::any_of(all.begin(), all.end(), [&name](const storage::ProjectSummary& other) { return other.name == name; }); };
    timeline::Project project;
    // Some of the earlier ones may be deleted.
    for (size_t number = all.size() + 1; project.name.empty() || isTaken(project.name); number++) project.name = "Project " + std::to_string(number);
    project.canvas = canvas;
    return tools.store.create(project, id);
}

}  // namespace kortavo::studio
