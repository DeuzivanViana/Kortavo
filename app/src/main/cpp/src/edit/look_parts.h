// The look of a clip in the parts a person thinks of, to give some of them to other clips.
#pragma once

#include <span>
#include <string_view>

#include "timeline/project.h"

namespace kortavo::edit {

enum class LookPart { Text, Filter, Adjust, Effects, Animation, Blend, Place, Crop, Mask, Key, Solid };

struct LookPartEntry {
    LookPart part;
    std::string_view label;
    // Whether clips like this one have the part at all.
    bool (*fits)(const timeline::Project& project, const timeline::Clip& clip);
    void (*give)(const timeline::Clip& from, timeline::Clip& to);
};
std::span<const LookPartEntry> lookParts();

// Whether the part of the clip is anything but what a new clip has.
bool isSet(const LookPartEntry& entry, const timeline::Clip& clip);

}  // namespace kortavo::edit
