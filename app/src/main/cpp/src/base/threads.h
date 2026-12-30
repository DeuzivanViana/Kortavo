#pragma once

#ifdef __linux__  // Android too
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace kortavo {

// On Linux a thread has a priority of its own. Where the system does not allow it, nothing changes.
inline void setNiceness([[maybe_unused]] int value) {
#ifdef __linux__
    setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), value);
#endif
}

// For threads whose work can wait, such as making thumbnails: the screen, the sound and the preview go before them.
inline void stepBack() { setNiceness(10); }
// For the sound: an ear notices the shortest gap.
inline void stepForward() { setNiceness(-16); }

}  // namespace kortavo
