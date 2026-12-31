// What can be exchanged to make another movie out of an edit: the places where videos and photos are shown, and the texts.
#pragma once

#include <string>
#include <vector>

#include "base/status.h"
#include "timeline/project.h"

namespace kortavo::edit {

// Clips that show the same: one stretch of a file, though it may be cut into pieces or lie there twice, or one photo. The
// sound that was taken out of a video belongs to it.
struct Place {
    std::vector<timeline::ClipId> clips;
    timeline::AssetId asset = timeline::AssetId::None;
    Micros from = 0, to = 0;  // in the file
    Micros start = 0;         // when it is seen first

    Micros length() const { return to - from; }
};

// Texts that say the same.
struct TextPlace {
    std::vector<timeline::ClipId> clips;
    std::string text;
    Micros start = 0;
};

// In the order they are seen, those in groups too. What is locked or hidden is none, and captions are none.
std::vector<Place> placesOf(const timeline::Project& project);
std::vector<TextPlace> textPlacesOf(const timeline::Project& project);

// Shows another file there. No clip changes its length: a video that is too short is slowed down. Changes nothing when it fails.
Status fillPlace(timeline::Project& project, const Place& place, timeline::AssetId with);
void writePlace(timeline::Project& project, const std::vector<timeline::ClipId>& clips, const std::string& text);

bool hasCaptions(const timeline::Project& project);
void removeCaptions(timeline::Project& project);

}  // namespace kortavo::edit
