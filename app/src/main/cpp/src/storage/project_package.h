// A whole project in one file, to go on with it on another device: a tar with project.json first and then every imported file
// that is used, under a number. Fonts of the user go along.
#pragma once

#include <string>

#include "base/progress.h"
#include "storage/project_store.h"
#include "storage/user_fonts.h"

namespace kortavo::storage {

inline constexpr char kPackageExtension[] = ".kortavo";

// Writes the project to `path`. Nothing stays there when it fails.
Status packProject(const ProjectStore& store, const UserFonts& fonts, const std::string& id, const std::string& path, Progress& progress);
// Makes a project of such a file, which may come from anybody: only files the project names are taken, into its own folder,
// and its fonts, which stay for other projects.
// Nothing stays when it fails.
Status unpackProject(ProjectStore& store, UserFonts& fonts, const std::string& path, Progress& progress, std::string& id);

}  // namespace kortavo::storage
