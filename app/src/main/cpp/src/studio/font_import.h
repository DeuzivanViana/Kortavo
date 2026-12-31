#pragma once

#include <functional>
#include <string>
#include <vector>

#include "studio/tools.h"
#include "studio/worker.h"

namespace kortavo::studio {

struct ImportedFonts {
    std::vector<std::string> ids;
    std::string problem;  // about what could not be used
};

// Adds the fonts in the chosen files, for all projects. A ZIP brings all it has.
void importFonts(Tools& tools, Worker& worker, std::vector<PickedFile> files, std::function<void(const ImportedFonts&)> done);

}  // namespace kortavo::studio
