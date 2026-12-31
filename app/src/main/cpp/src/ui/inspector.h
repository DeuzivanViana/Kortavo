#pragma once

#include <map>

#include "ui/tools.h"

namespace kortavo::ui {

// The right of a computer's window: the pages about the selected clip, or what the project is like when none is.
class Inspector {
public:
    explicit Inspector(Desk& desk) : desk_(desk) {}

    // Opens the page that was open last for a clip of this kind.
    void open();
    // Names of the sections, and below them of the pages in the open one.
    void drawTabs(Painter& p, Rect rect);
    static constexpr float kTabs = 78;
    // With nothing selected.
    void drawProject(Painter& p, Rect rect);
    // While several clips are chosen.
    void drawChoice(Painter& p, Rect rect);

private:
    std::vector<const Tool*> pages() const;
    const Tool* current(const std::vector<const Tool*>& pages) const;
    void show(const Tool* page);

    Desk& desk_;
    std::map<size_t, const Tool*> last_;  // by the kind of content
    Scroll scroll_;
};

}  // namespace kortavo::ui
