#include "ui/inspector.h"

#include <algorithm>
#include <array>

#include "ui/clip_name.h"
#include "ui/panels.h"
#include "ui/tab_strip.h"

namespace kortavo::ui {
namespace {

constexpr std::array<std::pair<Section, std::string_view>, 4> kSections{{{Section::Basic, "Basic"}, {Section::Look, "Look"}, {Section::Motion, "Motion"}, {Section::Sound, "Sound"}}};

}  // namespace

std::vector<const Tool*> Inspector::pages() const {
    std::vector<const Tool*> pages = toolsFor(desk_.session());
    std::erase_if(pages, [](const Tool* tool) { return tool->section == Section::Action || tool->section == Section::Phone; });
    // In the order of the sections.
    std::stable_sort(pages.begin(), pages.end(), [](const Tool* a, const Tool* b) { return a->section < b->section; });
    return pages;
}

const Tool* Inspector::current(const std::vector<const Tool*>& pages) const {
    if (pages.empty()) return nullptr;
    const auto last = last_.find(desk_.session().selected()->content.index());
    if (last != last_.end() && std::find(pages.begin(), pages.end(), last->second) != pages.end()) return last->second;
    return pages.front();
}

void Inspector::show(const Tool* page) {
    last_[desk_.session().selected()->content.index()] = page;
    desk_.closePanel();
    page->run(desk_);
}

void Inspector::open() {
    if (desk_.session().selected() == nullptr) return;
    if (const Tool* page = current(pages())) page->run(desk_);
}

void Inspector::drawTabs(Painter& p, Rect rect) {
    if (desk_.session().selected() == nullptr) return;
    const std::vector<const Tool*> pages = this->pages();
    const Tool* open = current(pages);
    if (open == nullptr) return;
    Rect sections = rect.cutTop(p.u(38));
    p.canvas.fill({sections.x, sections.bottom() - p.u(1), sections.w, p.u(1)}, color::line, 0);
    const auto firstOf = [&pages](Section section) {
        const auto found = std::find_if(pages.begin(), pages.end(), [section](const Tool* tool) { return tool->section == section; });
        return found == pages.end() ? nullptr : *found;
    };
    const auto count = std::count_if(kSections.begin(), kSections.end(), [&](const auto& section) { return firstOf(section.first) != nullptr; });
    const float width = sections.w / static_cast<float>(count);
    for (const auto& [section, name] : kSections) {
        const Tool* first = firstOf(section);
        if (first != nullptr) drawWordTab(p, sections.cutLeft(width), name, open->section == section, [this, first] { show(first); });
    }
    std::vector<const Tool*> shown;
    std::vector<std::string_view> names;
    int on = 0;
    for (const Tool* tool : pages) {
        if (tool->section != open->section) continue;
        if (tool == open) on = static_cast<int>(shown.size());
        shown.push_back(tool);
        names.push_back(tool->label == "Write" ? "Text" : tool->label);
    }
    p.chips(rect.inset(p.u(size::gutter), p.u(3)), names, on, scroll_, [this, shown](int i) { show(shown[static_cast<size_t>(i)]); });
}

void Inspector::drawProject(Painter& p, Rect rect) {
    const timeline::Project& project = desk_.session().project();
    size_t clips = 0;
    for (const timeline::Track& track : project.tracks) clips += track.clips.size();
    const std::array<std::pair<std::string_view, std::string>, 5> facts{{
        {"Name", project.name},
        {"Format", std::to_string(project.canvas.ratioWidth) + ":" + std::to_string(project.canvas.ratioHeight)},
        {"Length", preciseClockText(project.duration())},
        {"Clips", std::to_string(clips)},
        {"Tracks", std::to_string(project.tracks.size())},
    }};
    rect = rect.inset(p.u(size::gutter), p.u(4));
    for (const auto& [name, value] : facts) {
        Rect row = rect.cutTop(p.u(30));
        p.label(row.cutLeft(p.u(84)), name, Font::Body, color::muted);
        p.label(row, value);
    }
    rect.cutTop(p.u(10));
    p.button(rect.cutTop(p.u(size::button)), "Change the format", [this] { desk_.open(panels::canvas(desk_)); }, ButtonStyle::Plain, Icon::Ratio);
    rect.cutTop(p.u(14));
    if (rect.h >= p.u(30)) p.paragraph(rect, "Click a clip to change it here.", Font::Small, color::faint);
}

void Inspector::drawChoice(Painter& p, Rect rect) {
    constexpr size_t kColumns = 3;
    const std::vector<const Tool*> tools = toolsFor(desk_.session());
    rect = rect.inset(p.u(size::gutter), p.u(4));
    p.label(rect.cutTop(p.u(30)), std::to_string(desk_.session().chosen().size()) + " clips chosen", Font::Body, color::muted);
    const float gap = p.u(8), width = (rect.w - gap * (kColumns - 1)) / kColumns, height = p.u(58);
    for (size_t i = 0; i < tools.size(); i++) {
        const Rect place{rect.x + static_cast<float>(i % kColumns) * (width + gap), rect.y + static_cast<float>(i / kColumns) * (height + gap), width, height};
        p.tile(place, tools[i]->icon, tools[i]->label, false, [this, tool = tools[i]] { tool->run(desk_); });
    }
}

}  // namespace kortavo::ui
