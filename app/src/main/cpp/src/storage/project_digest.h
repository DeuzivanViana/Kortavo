#pragma once

#include <optional>
#include <string>

#include "base/time.h"

namespace kortavo::storage {

// What the list shows of a project, kept in a small file beside it: reading the whole project of a long movie takes a
// noticeable part of a second, and the list would do it for every one there is.
struct ProjectDigest {
    std::string name;
    Micros duration = 0;
};

// Tells a project file from what it was before and will be later. Asked for before it is read: it may be written meanwhile.
// Empty when there is none.
std::string stampOf(const std::string& projectFile);
// Nothing when there is no digest at `path`, or when it is of another stamp.
std::optional<ProjectDigest> readDigest(const std::string& path, const std::string& stamp);
// It only saves time, so it does not matter when it cannot be written.
void writeDigest(const std::string& path, const std::string& stamp, const ProjectDigest& digest);

}  // namespace kortavo::storage
