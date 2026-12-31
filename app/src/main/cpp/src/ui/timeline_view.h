#pragma once

#include <functional>
#include <optional>

#include "studio/session.h"
#include "ui/painter.h"

namespace kortavo::ui {

// The tracks. On a phone they lie under a playhead that stands still in the middle: the finger moves the time, not the line. In
// a wide window of a computer the time stands still, and the playhead moves over it.
class TimelineView {
public:
    struct Actions {
        std::function<void()> addMedia;
        std::function<void(timeline::TrackKind)> addTo;        // the plus of an empty section was tapped
        std::function<void(timeline::ClipId)> openTransition;  // of the cut after this clip
        std::function<void()> openClip;                        // the selected one was tapped again
        std::function<void(Point)> openMenu;                   // of the selected one, on a computer
    };

    TimelineView(studio::Session& session, Actions actions) : session_(session), actions_(std::move(actions)) {}

    enum class Way { Phone, Computer };
    void draw(Painter& p, const Rect& rect, Way way = Way::Phone);
    void zoom(float times);
    // How near it is, from 0 to 1, for a slider.
    float nearness() const;
    void setNearness(float part);
    // All of the movie at once.
    void showAll();
    // Files that are carried over it, or nothing any more.
    void setCarrying(std::optional<Point> at) { over_ = at; }
    struct Landing {
        bool onMain;
        Micros time;
    };
    // Where they would land. Nothing: not on the tracks.
    std::optional<Landing> landingAt(Point at) const;
    // Marks the moment of the playhead, or takes the mark away.
    void toggleMark();
    // Whether clips that are moved stick to what is near.
    void toggleSnapping();

private:
    // A clip that is held and moved about.
    struct Carried {
        timeline::ClipId clip;
        timeline::TrackId home;  // where it was when it was taken
        bool onMain;
        bool withChosen;  // all that are chosen go along
        Micros grab;  // from its start to the finger
        float startY;
        Point finger;
    };
    // An edge that is pulled.
    struct Trimmed {
        timeline::ClipId clip;
        bool atStart;
        Micros edge, end;  // as they were: the edge, and where the clip ended
        Micros anchor;     // and the time in the middle
    };

    // One place on the screen and the time there; everything else follows from it.
    float fixedX() const { return isFixed_ ? area_.x + (kHeads + 10) * unit_ : area_.center().x; }
    Micros fixedTime() const { return trimmed_ ? trimmed_->anchor : isFixed_ ? shown_ : session_.playhead(); }
    float xOf(Micros time) const { return fixedX() + static_cast<float>(toSeconds(time - fixedTime())) * perSecond_ * unit_; }
    Micros timeAt(float x) const { return fixedTime() + spanOf(x - fixedX()); }
    Micros spanOf(float pixels) const { return fromSeconds(pixels / (perSecond_ * unit_)); }

    // A row of the timeline: a track, or the place where the first one of its kind will be.
    struct Lane {
        timeline::TrackKind kind;
        const timeline::Track* track;  // null: none yet
        bool first;                    // of its kind
        Rect place;
    };

    void noteTouches(Painter& p, const Rect& rect);
    void glide(Painter& p);
    void drawMarkers(Painter& p, const Rect& rect);
    void drawPlayhead(Painter& p, const Rect& rect);
    void drawMagnet(Painter& p, const Rect& rect);
    // On a computer.
    void drawFixed(Painter& p, Rect rect);
    void drawFixedRuler(Painter& p, const Rect& rect);
    void drawHeads(Painter& p, const Rect& rect, const std::vector<Lane>& lanes);
    void drawScrollbar(Painter& p, const Rect& rect);
    void drawLanding(Painter& p, const Rect& rect);
    void noteMouse(Painter& p, const Rect& rect);
    void choose(const Rect& band);
    void followPlayhead();
    bool isOnPage(Micros time) const;
    void scrollTo(Micros time);
    void toggleSeen(timeline::TrackId track);
    float laneHeight(timeline::TrackKind kind) const;
    float names() const;  // the column at the left, in units
    void seekTo(Point at);
    Micros rulerStep() const;
    void drawRuler(Painter& p, const Rect& rect);
    std::vector<Lane> lanesIn(const Rect& rect) const;
    void drawSkeleton(Painter& p, const Rect& rect, const std::vector<Lane>& lanes);
    void drawNames(Painter& p, const Rect& rect, const std::vector<Lane>& lanes);
    void toggleLock(timeline::TrackId track);
    void drawTracks(Painter& p, const Rect& rect);
    void drawClip(Painter& p, const Rect& rect, const timeline::Clip& clip, const timeline::Track& track);
    void drawChoice(Painter& p, const Rect& rect, const timeline::Clip& clip, bool onMain);
    void noteCarry(Painter& p, const Rect& rect, const timeline::Clip& clip, bool onMain);
    void drawPictures(Painter& p, const Rect& rect, const timeline::Clip& clip, const timeline::Asset& asset);
    void drawWaveform(Painter& p, const Rect& rect, const timeline::Clip& clip, const timeline::Asset& asset);
    void drawKeyframes(Painter& p, const Rect& rect, const timeline::Clip& clip);
    void drawHandles(Painter& p, const Rect& rect, const timeline::Clip& clip);
    void drawCuts(Painter& p, const Rect& lane, const timeline::Track& track);

    void carry(Painter& p);
    void moveCarried();
    // Where the carried clip begins, with the finger over `under`.
    Micros startOfCarried(const timeline::Project& project, const timeline::Clip& clip, Micros under);
    void moveChosen(Micros under);
    void trim(Micros at);
    void endTrim();
    // The time or something near it worth stopping at, which the finger feels.
    Micros snapReach() const;
    void showGuide(std::optional<Micros> target);

    studio::Session& session_;
    Actions actions_;
    Rect area_;
    float unit_ = 1;
    bool isFixed_ = false;  // the time, on a computer
    Micros shown_ = 0;      // there: the time at the left
    Micros seen_ = 0;       // the playhead of the last frame
    bool played_ = false;   // in the last frame
    bool scrubs_ = false;
    float stackTop_ = 0;    // where the first track begins below the ruler
    std::optional<std::pair<Point, Point>> band_;  // that is pulled over clips to choose them
    std::optional<Point> over_;
    std::vector<std::pair<timeline::ClipId, Rect>> placed_;
    std::optional<Rect> mainLane_;
    static constexpr float kHeads = 128;  // the names of the tracks on a computer
    float perSecond_ = 56;  // units: the zoom
    float glide_ = 0;       // units a second, after a throw
    Micros scrubStart_ = 0;
    Scroll lanes_;
    std::optional<Carried> carried_;
    std::optional<Trimmed> trimmed_;
    std::optional<Micros> guide_;
};

}  // namespace kortavo::ui
