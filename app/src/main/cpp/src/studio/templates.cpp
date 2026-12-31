#include "studio/templates.h"

#include <memory>

#include "storage/project_copy.h"
#include "studio/cover.h"

namespace kortavo::studio {

void saveAsTemplate(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&)> done) {
    worker.run(
        "Saving the template",
        [&tools, id, name](Progress& progress) {
            std::string copy;
            Status status = storage::copyProject(tools.store, id, tools.templates, name, progress, copy);
            timeline::Project project;
            // The one of the project may be older than its last changes.
            if (status.ok() && tools.templates.load(copy, project).ok()) (void)paintCover(tools, project, tools.templates.coverPath(copy));
            return status;
        },
        std::move(done));
}

void beginWithTemplate(Tools& tools, Worker& worker, const std::string& id, const std::string& name, std::function<void(const Status&, const std::string&)> done) {
    auto project = std::make_shared<std::string>();
    worker.run(
        "Beginning the project", [&tools, id, name, project](Progress& progress) { return storage::copyProject(tools.templates, id, tools.store, name, progress, *project); },
        [project, done = std::move(done)](const Status& status) { done(status, *project); });
}

}  // namespace kortavo::studio
