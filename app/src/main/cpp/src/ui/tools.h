// What can be done with the project or the selected clip, for whoever shows it: a bar of buttons on a phone, pages and a menu
// on a computer. A new tool is one entry of the tables in tool_bar.cpp.
#pragma once

#include <string_view>
#include <vector>

#include "ui/desk.h"

namespace kortavo::ui {

struct Selected;

// Where a tool of a clip stands on a computer. Action: a button or the menu, for what is done at once. The others are pages
// beside the player, under these names. Phone: nowhere, because there is another way.
enum class Section { Action, Basic, Look, Motion, Sound, Phone };

struct Tool {
    Icon icon;
    std::string_view label;
    bool (*fits)(const Selected&);  // null: always. While several are chosen, nothing is selected and none is asked.
    void (*run)(Desk&);
    Section section = Section::Action;
};

// Those that fit now: of what is selected, of what is chosen, or of the project.
std::vector<const Tool*> toolsFor(const studio::Session& session);
// False when none of them has this icon.
bool pressTool(Desk& desk, Icon icon);
void removeSelected(Desk& desk);

}  // namespace kortavo::ui
