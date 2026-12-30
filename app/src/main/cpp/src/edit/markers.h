#pragma once

#include <optional>

#include "timeline/project.h"

namespace kortavo::edit {

// The marker closest to `time`, when one is within `reach`.
std::optional<Micros> markerNear(const timeline::Project& project, Micros time, Micros reach);
// Marks `time`, or takes away the marker that is there.
void toggleMarker(timeline::Project& project, Micros time, Micros reach);

// Cuts the main clips at every marker. Returns how many cuts that made.
int cutAtMarkers(timeline::Project& project);
// Makes each main clip end at the marker after its beginning, so that the picture changes with the marks. Clips after the last
// marker, and those too short to get to one, stay as they are. Returns how many follow the marks.
int fitToMarkers(timeline::Project& project);

}  // namespace kortavo::edit
