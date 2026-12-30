#pragma once

namespace kortavo {

// Whether the phone has little memory left, for all of its apps. It then takes from programs what they have, piece by
// piece, and what they do begins to stumble: better to need less by then.
bool isMemoryTight();
// The same for what /proc/meminfo says.
bool isMemoryTight(const char* meminfo);

}  // namespace kortavo
