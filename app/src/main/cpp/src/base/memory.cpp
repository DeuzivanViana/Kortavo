#include "base/memory.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace kortavo {
namespace {

constexpr long long kLeast = 700'000;  // kilobytes; of large phones less than an eighth is little, too
constexpr long long kPart = 8;

long long numberAfter(const char* text, const char* name) {
    const char* const found = std::strstr(text, name);
    return found == nullptr ? -1 : std::strtoll(found + std::strlen(name), nullptr, 10);
}

}  // namespace

bool isMemoryTight(const char* meminfo) {
    const long long all = numberAfter(meminfo, "MemTotal:"), free = numberAfter(meminfo, "MemAvailable:");
    return all > 0 && free >= 0 && free < std::min(std::max(kLeast, all / kPart), all / 4);
}

bool isMemoryTight() {
    char text[512]{};
    std::FILE* const file = std::fopen("/proc/meminfo", "r");
    if (file == nullptr) return false;
    const size_t length = std::fread(text, 1, sizeof(text) - 1, file);
    std::fclose(file);
    text[length] = '\0';
    return isMemoryTight(text);
}

}  // namespace kortavo
