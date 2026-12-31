#include "studio/new_project.h"

namespace kortavo::studio {

Status newProject(Tools& tools, const timeline::Canvas& canvas, std::string& id) {
    timeline::Project project;
    project.name = "Project " + std::to_string(tools.store.list().size() + 1);
    project.canvas = canvas;
    return tools.store.create(project, id);
}

}  // namespace kortavo::studio
