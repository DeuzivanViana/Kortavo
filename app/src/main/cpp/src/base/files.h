#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/status.h"

namespace kortavo::files {

bool exists(const std::string& path);
int64_t sizeOf(const std::string& path);  // in bytes; 0 when there is none
std::optional<std::string> read(const std::string& path);
// The first bytes of it, at most so many: what is not known yet may be a movie of many gigabytes.
std::optional<std::string> readBeginning(const std::string& path, size_t most);
// What is in a folder, as paths; nothing when it cannot be read.
std::vector<std::string> entriesOf(const std::string& folder);
// Written under another name first and renamed when complete, so a full disk or a crash never leaves half a file.
Status write(const std::string& path, std::string_view contents);
// The same, and waits until it is on the disk: otherwise a phone that goes off just then may have the new name and nothing in
// it. For what nobody could make again, and not on the thread of the screen.
Status writeToDisk(const std::string& path, std::string_view contents);

std::string join(const std::string& folder, std::string_view name);
// "holiday.mp4" of "/a/b/holiday.mp4".
std::string nameOf(const std::string& path);
// "holiday" of it.
std::string stemOf(const std::string& path);
// "holiday.mp4", or "holiday 2.mp4" when there is one already, in `folder`.
std::string freePath(const std::string& folder, const std::string& name);


// `name`, which anybody may have written, as the name of one file: without folders, characters that some storage refuses, or
// more bytes than it takes. The extension stays.
std::string safeName(std::string_view name);

}  // namespace kortavo::files
