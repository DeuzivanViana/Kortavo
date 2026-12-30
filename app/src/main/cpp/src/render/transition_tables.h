// The parts of the table of transitions, each in the file of its name: transitions_light.cpp and so on.
#pragma once

#include <span>

#include "render/catalog.h"

namespace kortavo::render {

std::span<const TransitionEntry> lightTransitions();
std::span<const TransitionEntry> motionTransitions();
std::span<const TransitionEntry> shapeTransitions();
std::span<const TransitionEntry> digitalTransitions();
std::span<const TransitionEntry> matterTransitions();

}  // namespace kortavo::render
