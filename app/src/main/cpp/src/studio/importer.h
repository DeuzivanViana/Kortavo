#pragma once

#include <vector>

#include "edit/places.h"
#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Where imported files go.
enum class ImportAs { Main, Overlay, Sound, Replacement, Body, Skin, Lut };  // Skin: on the faces of the selected body; Lut: for the colors of the selected clip

// Copies the chosen files into the project, finds out what they are, and puts them on the timeline at the playhead.
// The worker must not outlive the session.
void importFiles(Session& session, Worker& worker, std::vector<PickedFile> files, ImportAs as);
// Copies them as well, and shows each in one of these places, in order. Those that are left over stay out.
void fillPlaces(Session& session, Worker& worker, std::vector<PickedFile> files, std::vector<edit::Place> places);
// The same for a file that is in the project's folder already, such as a recording; it goes to `at`.
bool addRecording(Session& session, const std::string& path, Micros at);

}  // namespace kortavo::studio
