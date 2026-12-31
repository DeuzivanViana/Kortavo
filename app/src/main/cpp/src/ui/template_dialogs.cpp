#include "ui/template_dialogs.h"

#include "studio/templates.h"

namespace kortavo::ui {

void askForTemplate(Host& host, const std::string& name, std::function<void(const std::string&)> answer) {
    host.ask(Dialog::prompt("Save as a template", name, "Save", std::move(answer)));
}

void keepTemplate(Host& host, const std::string& project, const std::string& name, std::function<void()> done) {
    studio::saveAsTemplate(host.tools(), host.worker(), project, name, [&host, done = std::move(done)](const Status& status) {
        if (status.ok()) host.say("Saved. To use it, begin a project \"From a template\"");
        else if (!status.wasCancelled()) host.say(status.message());
        if (done) done();
    });
}

}  // namespace kortavo::ui
