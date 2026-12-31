#pragma once

#include <span>

#include "ui/panel.h"

namespace kortavo::ui {

class StorageView;

// What is set once for all projects. The home screen shows it as a tab, the editor over itself.
class SettingsView {
public:
    // Without `storage` there is nothing to clear: a project is open.
    explicit SettingsView(Host& host, StorageView* storage = nullptr) : host_(host), storage_(storage) {}

    void draw(Painter& p, const Rect& rect);

private:
    enum class Tab { Themes, Editing, Export, Phone, Storage };

    void drawThemes(Painter& p, const Rect& rect);
    void drawEditing(Painter& p, const Rect& rect);
    void drawExport(Painter& p, const Rect& rect);
    void drawPhone(Painter& p, const Rect& rect);
    // A name with words to choose from below it.
    void choice(Painter& p, Column& rows, std::string_view name, std::span<const std::string_view> labels, int current, Scroll& scroll, const std::function<void(storage::Preferences&, int)>& set);

    Host& host_;
    StorageView* storage_;
    Tab tab_ = Tab::Themes;
    Scroll tabs_, scroll_, controls_, previews_, sizes_, rates_, codecs_;
    float length_ = 0;
};

}  // namespace kortavo::ui
