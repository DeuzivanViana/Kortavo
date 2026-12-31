#pragma once

#include "ui/panels.h"

namespace kortavo::ui {

// The left of a computer's window: everything that can be added, as pages that stay open.
class Library {
public:
    explicit Library(Desk& desk) : desk_(desk) {}

    // The page that was open last.
    panels::PanelPtr open() const;
    // The names of the pages, one below the other. `turn` is called when another one was chosen.
    void drawTabs(Painter& p, const Rect& rect, const std::function<void()>& turn);
    void showMedia() { page_ = 0; }

private:
    Desk& desk_;
    size_t page_ = 0;
    Scroll tabs_;
};

}  // namespace kortavo::ui
