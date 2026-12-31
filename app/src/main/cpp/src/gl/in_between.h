// Pictures that no camera took: finds where everything goes from one frame of a video to the next, and shows it on its
// way. So a slowed down video moves on evenly instead of standing still between its frames.
#pragma once

#include <map>
#include <memory>
#include <vector>

#include "gl/objects.h"
#include "media/frame.h"
#include "timeline/clip.h"

namespace kortavo::gl {

class InBetween {
public:
    // The pictures it makes come from `pool`.
    explicit InBetween(TargetPool& pool) : pool_(pool) {}

    struct Side {
        const media::FramePtr& frame;  // to know it again
        const Target& picture;
    };
    // What is seen after `part` of the way, from 0 to 1. The ways are found once for each two frames of a clip, as finely
    // as a canvas of `side` pixels needs it.
    TargetPool::Lent draw(timeline::ClipId clip, const Side& before, const Side& after, float part, int side);

    // Other pictures of the same two moments, on the ways and at the part of the last draw() for the clip.
    TargetPool::Lent drawAlike(timeline::ClipId clip, GLuint before, GLuint after, int width, int height);

    // Around each painting: what it had no use for is freed.
    void begin();
    void end();
    // Before the pool is emptied.
    void clear() { ways_.clear(); }

private:
    struct Programs {
        Programs();
        Program shrink, find, calm, trust, follow, mix;
    };
    // Where each part of one picture is in the other. Written as numbers of 16 bits, see kNumbers in the shaders.
    struct Ways {
        std::weak_ptr<const media::Frame> before, after;
        TargetPool::Lent onward, back;
        TargetPool::Lent fromBefore, fromAfter;  // see follow()
        float part = 0;
        TargetPool::Lent trust;  // one pixel: how much of the picture was found again
        bool used = true;
    };
    using Levels = std::vector<TargetPool::Lent>;  // the same picture ever smaller

    Levels shrunk(const Target& picture, int side);
    TargetPool::Lent find(const Levels& from, const Levels& to);
    // Where the pixels of the made picture come from in one of the two, and how sure that is.
    TargetPool::Lent follow(const Target& own, const Target& other, float part);

    TargetPool::Lent mix(const Ways& ways, GLuint before, GLuint after, int width, int height);

    TargetPool& pool_;
    TargetPool small_{32};  // its own: it needs many small ones at once
    std::unique_ptr<Programs> programs_;  // few videos need them
    std::map<timeline::ClipId, Ways> ways_;
};

}  // namespace kortavo::gl
