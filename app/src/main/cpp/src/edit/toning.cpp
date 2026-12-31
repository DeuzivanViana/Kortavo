#include "edit/toning.h"

#include <algorithm>
#include <cmath>

namespace kortavo::edit {

using timeline::kLeastToneStep;
using timeline::ToneCurve;
using timeline::TonePoint;

namespace {

const ToneCurve kStraight{{0, 0}, {1, 1}};

}  // namespace

size_t addTonePoint(ToneCurve& curve, TonePoint point) {
    if (curve.size() < 2) curve = kStraight;
    point = {std::clamp(point.x, 0.0f, 1.0f), std::clamp(point.y, 0.0f, 1.0f)};
    const auto away = [&](const TonePoint& other) { return std::fabs(other.x - point.x); };
    const auto nearest = std::min_element(curve.begin(), curve.end(), [&](const TonePoint& a, const TonePoint& b) { return away(a) < away(b); });
    if (curve.size() >= timeline::kMostTonePoints || away(*nearest) < kLeastToneStep) return static_cast<size_t>(nearest - curve.begin());
    const auto next = std::find_if(curve.begin(), curve.end(), [&](const TonePoint& other) { return other.x > point.x; });
    const auto place = static_cast<size_t>(next - curve.begin());
    curve.insert(next, point);
    return place;
}

void moveTonePoint(ToneCurve& curve, size_t place, TonePoint to) {
    if (place >= curve.size()) return;
    const float least = place == 0 ? 0 : curve[place - 1].x + kLeastToneStep, most = place + 1 == curve.size() ? 1 : curve[place + 1].x - kLeastToneStep;
    curve[place] = {std::clamp(to.x, least, std::max(least, most)), std::clamp(to.y, 0.0f, 1.0f)};
}

bool canRemoveTonePoint(const ToneCurve& curve, size_t place) { return place > 0 && place < curve.size() - std::min<size_t>(curve.size(), 1); }

void removeTonePoint(ToneCurve& curve, size_t place) {
    if (!canRemoveTonePoint(curve, place)) return;
    curve.erase(curve.begin() + static_cast<std::ptrdiff_t>(place));
    if (curve == kStraight) curve.clear();
}

}  // namespace kortavo::edit
