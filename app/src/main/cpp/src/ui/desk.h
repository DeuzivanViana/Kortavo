#pragma once

#include <memory>

#include "studio/session.h"
#include "ui/screen.h"

namespace kortavo::ui {

class Panel;

// What the parts of the editor work with: the open project, and the place where a panel can be opened.
class Desk {
public:
    virtual ~Desk() = default;

    virtual studio::Session& session() = 0;
    virtual Host& host() = 0;
    // Over the one that is open, which the user can go back to.
    virtual void open(std::unique_ptr<Panel> panel) = 0;
    // With all it lies over.
    virtual void closePanel() = 0;
    virtual void showSettings() = 0;
    // Files that a mouse carries from a panel to the timeline: `picture` is shown where they are. Only a computer has room for
    // both. dropFiles() is true when they lie on the timeline now.
    virtual void carryFiles(std::shared_ptr<const Pixels> picture, Point at) = 0;
    virtual bool dropFiles(std::vector<studio::PickedFile> files) = 0;
};

}  // namespace kortavo::ui
