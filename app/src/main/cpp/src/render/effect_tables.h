// The parts of the table of effects that have a file of their own: effects_beat.cpp and so on.
#pragma once

#include <span>

#include "render/catalog.h"

namespace kortavo::render {

std::span<const EffectEntry> beatEffects();
std::span<const EffectEntry> auraEffects();
std::span<const EffectEntry> glitchEffects();

}  // namespace kortavo::render
