// The points of a curve that changes light.
#pragma once

#include "timeline/grading.h"

namespace kortavo::edit {

// Puts one there and returns its place in the curve, which begins as a straight line with its two ends. When there are
// enough, or one is there already, it is the nearest.
size_t addTonePoint(timeline::ToneCurve& curve, timeline::TonePoint point);
// Not past those beside it.
void moveTonePoint(timeline::ToneCurve& curve, size_t place, timeline::TonePoint to);
// Not one of the ends.
bool canRemoveTonePoint(const timeline::ToneCurve& curve, size_t place);
void removeTonePoint(timeline::ToneCurve& curve, size_t place);

}  // namespace kortavo::edit
