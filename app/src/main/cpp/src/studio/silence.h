#pragma once

#include "studio/session.h"
#include "studio/worker.h"

namespace kortavo::studio {

// Which silences go, and how much of them stays.
struct SilenceRule {
    static constexpr float kLeast = 0.1f, kMost = 2, kMostAir = 0.3f;  // seconds

    float shortest = 0.8f;  // seconds without a voice, from which on it is cut
    float air = 0.15f;      // seconds that stay before and after each phrase; never more than half of the silence in all

    bool operator==(const SilenceRule&) const = default;
};

// Takes the parts out in which nobody speaks: of the clip `only`, on any track, which alone is listened to, or without one
// of the main track. One step to undo.
void cutSilences(Session& session, Worker& worker, const SilenceRule& rule, timeline::ClipId only = timeline::ClipId::None);

}  // namespace kortavo::studio
