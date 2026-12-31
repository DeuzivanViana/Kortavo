#pragma once

#include <memory>
#include <vector>

#include "storage/project_store.h"
#include "ui/panel.h"

namespace kortavo::ui {

// How much room the projects take, and what of it can go. For when no project is open: an open one uses its files.
class StorageView {
public:
    explicit StorageView(Host& host) : host_(host) {}

    // Looks at the files again, away from the screen.
    void measure();
    void draw(Painter& p, const Rect& rect);
    // "240 MB"; empty as long as nobody knows. Of a template too.
    std::string sizeOf(const std::string& project) const;

private:
    struct Entry {
        std::string id, name;
        storage::ProjectSize size;
    };
    struct Use {
        std::vector<Entry> projects, templates;  // the largest first
        int64_t exports = 0, free = 0;
    };

    void drawPart(Painter& p, const Rect& row, std::string_view name, int64_t bytes, std::string_view about, Painter::Action clear) const;
    void askFor(const Entry& project);
    void clearPreviews(const std::vector<std::string>& projects);
    void after(const Status& status, std::string done);

    Host& host_;
    std::shared_ptr<const Use> use_;  // null: not known yet
    Scroll scroll_;
    float length_ = 0;
    std::shared_ptr<const int> life_ = std::make_shared<const int>(0);
};

}  // namespace kortavo::ui
