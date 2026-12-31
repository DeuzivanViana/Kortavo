#pragma once

#include <functional>
#include <string>

#include "ui/screen.h"

namespace kortavo::ui {

// Asks for the name of a new template, beginning with that of the project.
void askForTemplate(Host& host, const std::string& name, std::function<void(const std::string&)> answer);
// Makes one of the project as it was saved last, and tells how that went.
void keepTemplate(Host& host, const std::string& project, const std::string& name, std::function<void()> done = {});

}  // namespace kortavo::ui
