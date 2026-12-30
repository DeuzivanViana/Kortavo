#include <algorithm>
#include <vector>

#include "render/catalog.h"
#include "render/find_entry.h"
#include "render/transition_tables.h"

namespace kortavo::render {
namespace {

constexpr std::string_view kGroups[] = {"Fade", "Light", "Move", "Zoom", "Wipe", "Shape", "Glitch", "Warp", "Texture", "3D"};  // as TransitionGroup

// In the order of the groups.
std::vector<TransitionEntry> allTransitions() {
    std::vector<TransitionEntry> all;
    for (const auto part : {lightTransitions(), motionTransitions(), shapeTransitions(), digitalTransitions(), matterTransitions()}) all.insert(all.end(), part.begin(), part.end());
    std::stable_sort(all.begin(), all.end(), [](const TransitionEntry& a, const TransitionEntry& b) { return a.group < b.group; });
    return all;
}

}  // namespace

std::span<const TransitionEntry> transitions() {
    static const std::vector<TransitionEntry> kAll = allTransitions();
    return kAll;
}
const TransitionEntry* findTransition(std::string_view id) { return findEntry(transitions(), id); }
std::span<const std::string_view> transitionGroups() { return kGroups; }

}  // namespace kortavo::render
