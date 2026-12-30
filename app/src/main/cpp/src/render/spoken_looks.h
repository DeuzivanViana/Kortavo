#pragma once

#include <span>

#include "render/catalog.h"

namespace kortavo::render {

// Ready looks that are about the word being said. text_presets.cpp adds them to the others.
std::span<const TextPresetEntry> spokenLooks();

}  // namespace kortavo::render
