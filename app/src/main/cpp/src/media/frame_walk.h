#pragma once

#include <chrono>
#include <optional>

#include "media/frame.h"

namespace kortavo::media {

// A decoder that gives the pictures of a file one after the other. platform/ has the one of the phone.
class PictureDecoder {
public:
    struct Picture {
        Micros time = 0;
        size_t id = 0;  // for the decoder
    };

    virtual ~PictureDecoder() = default;
    // The next one, which goes to show() or drop(). Nothing at the end of the file, or when the decoder has failed.
    virtual std::optional<Picture> next() = 0;
    virtual bool failed() const = 0;
    // Null when it does not come, and then none will.
    virtual FramePtr show(const Picture& picture) = 0;
    virtual void drop(const Picture& picture) = 0;
    // Goes on at the last sync point before `time`: a picture that needs none before it. Pictures not shown yet are gone.
    virtual void seek(Micros time) = 0;
    // Where seek(time) would go on, without going there.
    virtual Micros syncBefore(Micros time) = 0;
};

// Finds the picture of any moment with such a decoder, going back as rarely as it can: every way back leads over a sync
// point, and all pictures from there on are decoded again.
class FrameWalk {
public:
    using Clock = std::chrono::steady_clock;

    explicit FrameWalk(PictureDecoder& decoder) : decoder_(decoder) {}

    // The picture at `time`. With `until`, one on the way to it, with `there` false, when it takes longer, and right after a
    // seek; the next call goes on from there. Null when the decoder has failed.
    FramePtr to(Micros time, std::optional<Clock::time_point> until, bool& there);
    // The same, or where a seek leads, whatever comes sooner.
    FramePtr near(Micros time);
    // The one after the last that was given, which is then the last. Null at the end of the file.
    FramePtr after();

private:
    // Whether a seek leads further than decoding on.
    bool isWorthASeek(Micros time);
    void seek(Micros time);
    FramePtr show(const PictureDecoder::Picture& picture, bool isFirst);

    PictureDecoder& decoder_;
    std::optional<PictureDecoder::Picture> following_;  // decoded already, after the one that is shown
    Micros position_ = 0;                               // of the last one decoded
    bool ended_ = false;
    // What was asked for when it last began anew, and whether the first picture from there is still shown. That one may be
    // later: files begin late, and some decoders leave out what they cannot make.
    Micros begunFor_ = 0;
    bool isFirst_ = true;
    FramePtr frame_;
};

}  // namespace kortavo::media
