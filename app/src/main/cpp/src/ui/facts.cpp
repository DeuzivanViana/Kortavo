#include "ui/facts.h"

namespace kortavo::ui {

std::string sizeText(int64_t bytes) {
    const double megabytes = static_cast<double>(bytes) / 1e6;
    if (megabytes >= 1000) return written("%.1f GB", megabytes / 1000);
    return written(megabytes >= 10 ? "%.0f MB" : "%.1f MB", megabytes);
}

void drawFacts(Painter& p, Rect& rect, std::span<const Fact> facts) {
    const float half = (rect.w - p.u(12)) / 2;
    for (size_t i = 0; i < facts.size(); i += 2) {
        Rect row = rect.cutTop(p.u(kFactHeight));
        for (size_t side = 0; side < 2 && i + side < facts.size(); side++) {
            Rect fact = side == 0 ? row.cutLeft(half) : row.cutRight(half);
            p.label(fact.cutTop(p.u(14)), facts[i + side].name, Font::Small, color::faint);
            p.label(fact.cutTop(p.u(17)), facts[i + side].value, Font::Body);
        }
    }
}

}  // namespace kortavo::ui
