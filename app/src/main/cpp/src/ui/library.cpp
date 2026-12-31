#include "ui/library.h"

#include <algorithm>
#include <iterator>

#include "ui/tab_strip.h"

namespace kortavo::ui {
namespace {

struct Page {
    Icon icon;
    std::string_view name;
    panels::PanelPtr (*make)(Desk&);
};

// A new page is a line here.
constexpr Page kPages[] = {
    {Icon::Media, "Media", panels::addMedia},          {Icon::Overlay, "Overlay", panels::addOverlay}, {Icon::Music, "Audio", panels::sounds},
    {Icon::Text, "Text", panels::texts},               {Icon::Caption, "Captions", panels::captions},  {Icon::Effect, "Effects", panels::effects},
    {Icon::Transition, "Transitions", panels::transitions}, {Icon::Filter, "Filters", panels::filters},     {Icon::Sticker, "Shapes", panels::shapes},
    {Icon::More, "More", panels::more},
};
constexpr float kRow = 50, kLeastRow = 42;

}  // namespace

panels::PanelPtr Library::open() const { return kPages[page_].make(desk_); }

void Library::drawTabs(Painter& p, const Rect& rect, const std::function<void()>& turn) {
    const Painter::Clipped clipped = p.clip(rect);
    constexpr auto kCount = static_cast<float>(std::size(kPages));
    const float height = std::clamp(rect.h / kCount, p.u(kLeastRow), p.u(kRow));
    p.scroll(rect, tabs_, height * kCount, Axis::Down);
    for (size_t i = 0; i < std::size(kPages); i++) {
        const Rect place{rect.x, rect.y + static_cast<float>(i) * height - tabs_.at, rect.w, height};
        if (!p.visible(place)) continue;
        drawIconTab(p, place, kPages[i].icon, kPages[i].name, i == page_, [this, i, turn] {
            page_ = i;
            turn();
        });
    }
}

}  // namespace kortavo::ui
