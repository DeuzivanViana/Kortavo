#pragma once

#include <map>
#include <memory>

#include "storage/project_store.h"
#include "ui/settings_view.h"
#include "ui/storage_view.h"

namespace kortavo::ui {

// The list of projects.
class HomeScreen final : public Screen {
public:
    explicit HomeScreen(Host& host);

    void update() override;
    void draw(Painter& p, const Rect& safe) override;
    bool onKey(Key key) override;

private:
    enum class Page { Projects, Settings };

    void drawBar(Painter& p, Rect rect);
    void drawProjects(Painter& p, const Rect& rest);
    void drawTabs(Painter& p, Rect rect);
    void drawPlus(Painter& p, const Rect& place);
    void drawStarts(Painter& p, const Rect& above);
    void drawPicture(Painter& p, const Rect& rect, const storage::ProjectSummary& project);
    void drawNothing(Painter& p, const Rect& rest);
    void reload();
    void makeMissingCovers();
    void create(int ratioWidth, int ratioHeight, bool asFirst);
    void pack(const storage::ProjectSummary& project);
    void unpack();
    void showMenu(const storage::ProjectSummary& project);
    void run(const Status& status);
    void drawCard(Painter& p, const Rect& rect, const storage::ProjectSummary& project);
    std::shared_ptr<const Pixels> coverOf(const storage::ProjectSummary& project);

    Host& host_;
    std::vector<storage::ProjectSummary> projects_;
    std::map<std::string, std::shared_ptr<const Pixels>> covers_;
    bool coversWereBusy_ = true;
    Scroll scroll_;
    bool starting_ = false;  // the formats for a new project are open
    Page page_ = Page::Projects;
    StorageView storage_;
    SettingsView settings_;
};

}  // namespace kortavo::ui
