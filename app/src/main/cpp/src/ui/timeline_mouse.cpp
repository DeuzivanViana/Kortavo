// The timeline in a wide window of a computer: the time stands still, the playhead moves over it.
#include <algorithm>
#include <cmath>

#include "ui/timeline_view.h"

namespace kortavo::ui {

using timeline::ClipId;
using timeline::TrackKind;

namespace {

constexpr float kRuler = 26, kBar = 10, kNotch = 60;
constexpr float kLeastThumb = 40;
constexpr float kPull = 0.15f;  // how much a playhead that is pulled over an edge moves the tracks, of how far it is

std::string_view nameOfKind(TrackKind kind) {
    switch (kind) {
        case TrackKind::Main: return "Main";
        case TrackKind::Overlay: return "Overlay";
        case TrackKind::Effect: return "Effects";
        case TrackKind::Text: return "Text";
        case TrackKind::Caption: return "Captions";
        case TrackKind::Audio: return "Audio";
    }
    return {};
}

}  // namespace

float TimelineView::names() const { return isFixed_ ? kHeads : 27; }

float TimelineView::laneHeight(TrackKind kind) const {
    switch (kind) {
        case TrackKind::Main: return isFixed_ ? 66 : 54;
        case TrackKind::Overlay: return isFixed_ ? 44 : 38;
        case TrackKind::Audio: return isFixed_ ? 46 : 42;
        default: return 27;
    }
}

void TimelineView::scrollTo(Micros time) {
    const Micros seen = spanOf(area_.right() - fixedX());
    shown_ = std::clamp<Micros>(time, 0, std::max<Micros>(session_.project().duration() - seen / 3, 0));
}

// To where it went, page by page, unless the hand of the user is what moves. While the movie plays the page only turns when the
// playhead runs out of it: who scrolled away from the playhead looks at something else.
void TimelineView::followPlayhead() {
    const Micros now = session_.playhead(), before = std::exchange(seen_, now);
    const bool plays = session_.playing(), played = std::exchange(played_, plays);
    const bool starts = plays && !played;
    if ((now == before && !starts) || trimmed_ || carried_ || scrubs_) return;
    // A pause still moves it by the last bit that was heard; a seek, which pauses too, goes further or back.
    const bool ranThere = played && (plays || (now >= before && now - before < kSecond / 2));
    if (ranThere && !isOnPage(before)) return;
    if (!isOnPage(now)) scrollTo(now - spanOf((area_.right() - fixedX()) * 0.1f));
}

bool TimelineView::isOnPage(Micros time) const {
    const float x = xOf(time);
    return x >= fixedX() - 1 && x <= area_.right() - 16 * unit_;
}

void TimelineView::seekTo(Point at) {
    session_.pause();
    const float past = std::max(at.x - area_.right(), 0.0f) + std::min(at.x - fixedX(), 0.0f);
    if (scrubs_ && past != 0) scrollTo(shown_ + spanOf(past * kPull));
    session_.seek(std::max<Micros>(timeAt(std::clamp(at.x, fixedX(), area_.right())), 0));
}

void TimelineView::drawFixed(Painter& p, Rect rect) {
    carry(p);
    followPlayhead();
    const Painter::Clipped clipped = p.clip(rect);
    p.canvas.fill(rect, color::surface, 0);
    const Rect whole = rect;
    const Rect ruler = rect.cutTop(p.u(kRuler));
    drawScrollbar(p, rect.cutBottom(p.u(kBar)));

    // Few tracks stand in the middle.
    stackTop_ = 0;
    mainLane_.reset();
    const std::vector<Lane> lanes = lanesIn(rect);
    const float length = lanes.back().place.bottom() - rect.y + lanes_.at + p.u(10);
    stackTop_ = std::max((rect.h - length) / 2, 0.0f);

    noteMouse(p, rect);
    drawTracks(p, rect);
    drawFixedRuler(p, ruler);

    Rect clips = whole;
    clips.cutLeft(p.u(kHeads));
    clips.cutBottom(p.u(kBar));
    const Painter::Clipped beside = p.clip(clips);
    if (guide_) p.canvas.fill({xOf(*guide_) - p.u(0.5f), rect.y, p.u(1), rect.h}, color::accent, 0);
    drawMarkers(p, clips);
    drawLanding(p, rect);
    if (band_) {
        const auto& [from, to] = *band_;
        const Rect band{std::min(from.x, to.x), std::min(from.y, to.y), std::abs(to.x - from.x), std::abs(to.y - from.y)};
        p.canvas.fill(band, color::accent.withAlpha(0.14f), 0);
        p.canvas.outline(band, color::accent, 0, p.u(1));
    }
    drawPlayhead(p, clips);
}

// Numbers beside the long lines, and short ones between them.
void TimelineView::drawFixedRuler(Painter& p, const Rect& rect) {
    p.canvas.fill(rect, color::surface, 0);
    p.canvas.fill({rect.x, rect.bottom() - p.u(1), rect.w, p.u(1)}, color::line, 0);
    Rect times = rect;
    times.cutLeft(p.u(kHeads));
    const Painter::Clipped clipped = p.clip(times);
    constexpr int kParts = 5;
    const Micros step = rulerStep();
    const Micros to = timeAt(rect.right());
    for (Micros time = std::max<Micros>(0, timeAt(times.x) / step - 1) * step; time <= to; time += step) {
        const float x = xOf(time);
        p.canvas.fill({x, rect.y + p.u(5), p.u(1), rect.h - p.u(5)}, color::faint, 0);
        p.label({x + p.u(5), rect.y, p.u(60), rect.h - p.u(4)}, step < kSecond ? preciseClockText(time) : clockText(time), Font::Small, color::muted);
        for (int i = 1; i < kParts; i++) p.canvas.fill({xOf(time + step * i / kParts), rect.bottom() - p.u(6), p.u(1), p.u(5)}, color::line, 0);
    }
    p.onTouch(times, [this](Point at) { seekTo(at); });
    p.onDrag(times, {.begin = [this](Point at) {
                         scrubs_ = true;
                         seekTo(at);
                     },
                     .move = [this](Point at, Point) { seekTo(at); }, .end = [this](Point) { scrubs_ = false; }});
}

// Click where nothing is, pull a band over clips, and the wheel.
void TimelineView::noteMouse(Painter& p, const Rect& rect) {
    p.onTouch(rect, [this](Point at) {
        if (session_.choosing()) session_.stopChoosing();
        session_.select(ClipId::None);
        if (at.x >= fixedX()) seekTo(at);
    });
    p.onDrag(rect, {.begin = [this](Point at) { band_ = {at, at}; },
                    .move = [this](Point at, Point) {
                        if (band_) band_->second = at;
                    },
                    .end = [this](Point) {
                        const auto band = std::exchange(band_, std::nullopt);
                        if (!band) return;
                        const auto& [from, to] = *band;
                        choose({std::min(from.x, to.x), std::min(from.y, to.y), std::abs(to.x - from.x), std::abs(to.y - from.y)});
                    }});
    const Rect whole{rect.x, area_.y, rect.w, area_.h};
    p.touch.onPinch(whole, {.move = [this](const Pinch& pinch) {
                                const Micros kept = timeAt(pinch.from.x);
                                zoom(pinch.scale);
                                scrollTo(shown_ + kept - timeAt(pinch.from.x));
                            }, .end = {}});
}

void TimelineView::choose(const Rect& band) {
    std::vector<ClipId> clips;
    for (const auto& [id, place] : placed_) {
        const Rect both = place.intersected(band);
        if (both.w > 0 && both.h > 0) clips.push_back(id);
    }
    session_.stopChoosing();
    session_.select(clips.size() == 1 ? clips.front() : ClipId::None);
    if (clips.size() > 1) session_.startChoosing(std::move(clips));
}

// What each track is, and buttons to lock it and to hide or silence it.
void TimelineView::drawHeads(Painter& p, const Rect& rect, const std::vector<Lane>& lanes) {
    const Rect column{rect.x, rect.y, p.u(kHeads), rect.h};
    p.canvas.fill(column, color::surface, 0);
    p.canvas.fill({column.right() - p.u(1), column.y, p.u(1), column.h}, color::line, 0);
    p.onTap(column, {});
    p.touch.onWheel({rect.x, area_.y, rect.w, area_.h}, Axis::Any, [this](const Wheel& wheel) {
        const float turned = std::abs(wheel.across) > std::abs(wheel.down) ? wheel.across : wheel.down;
        if (wheel.shift) lanes_.at += turned * kNotch * unit_;
        else scrollTo(shown_ + spanOf(turned * kNotch * unit_));
    });
    TrackKind kind = TrackKind::Main;
    int number = 0;
    for (const Lane& lane : lanes) {
        number = lane.kind == kind ? number + 1 : 1;
        kind = lane.kind;
        Rect place{column.x, lane.place.y, column.w - p.u(1), lane.place.h};
        if (!p.visible(place)) continue;
        const timeline::Track& track = *lane.track;
        p.canvas.fill(place, color::raised.withAlpha(0.6f), 0);
        p.canvas.fill(place.cutLeft(p.u(3)), colorOf(lane.kind), 0);
        place.cutRight(p.u(4));
        const float button = p.u(26);
        const bool isSound = lane.kind == TrackKind::Audio, off = isSound ? track.muted : track.hidden;
        if (lane.kind != TrackKind::Main) {
            p.tool(place.cutRight(button), isSound ? (off ? Icon::Mute : Icon::Volume) : off ? Icon::EyeOff : Icon::Eye, off ? (isSound ? "Hear it" : "Show it") : isSound ? "Silence it" : "Hide it", [this, id = track.id] { toggleSeen(id); }, true, off);
        }
        p.tool(place.cutRight(button), track.locked ? Icon::Lock : Icon::Unlock, track.locked ? "Unlock the track" : "Lock the track", [this, id = track.id] { toggleLock(id); }, true, track.locked);
        place.cutLeft(p.u(8));
        p.label(place, std::string(nameOfKind(lane.kind)) + (lane.first && (&lane == &lanes.back() || (&lane + 1)->kind != lane.kind) ? "" : " " + std::to_string(number)), Font::Small, color::muted);
    }
}

void TimelineView::drawScrollbar(Painter& p, const Rect& rect) {
    p.canvas.fill(rect, color::surface, 0);
    Rect groove = rect;
    groove.cutLeft(p.u(kHeads));
    groove = groove.inset(p.u(4), p.u(2.5f));
    const float seen = static_cast<float>(spanOf(area_.right() - fixedX())), whole = std::max(static_cast<float>(session_.project().duration()) + seen * 2 / 3, seen);
    if (whole <= seen) return;
    const float width = std::max(groove.w * seen / whole, p.u(kLeastThumb)), room = groove.w - width, most = whole - seen;
    const Rect thumb{groove.x + room * std::clamp(static_cast<float>(shown_) / most, 0.0f, 1.0f), groove.y, width, groove.h};
    p.canvas.fill(thumb, p.hovered(rect) ? color::muted : color::faint, thumb.h / 2);
    p.onTap(rect, {});
    p.onDrag({rect.x, rect.y - p.u(2), rect.w, rect.h + p.u(2)}, {.begin = {}, .move = [this, from = shown_, room, most](Point, Point delta) { scrollTo(from + static_cast<Micros>(delta.x / std::max(room, 1.0f) * most)); }, .end = {}});
}

std::optional<TimelineView::Landing> TimelineView::landingAt(Point at) const {
    if (!isFixed_ || !area_.contains(at) || at.x < area_.x + kHeads * unit_) return std::nullopt;
    const bool isEmpty = session_.project().main().clips.empty();
    // Above the main track they lie over it; anywhere else they go into it.
    return Landing{isEmpty || !mainLane_ || at.y >= mainLane_->y, std::max<Micros>(timeAt(at.x), 0)};
}

void TimelineView::drawLanding(Painter& p, const Rect& rect) {
    if (!over_) return;
    const auto landing = landingAt(*over_);
    if (!landing) return;
    const float x = xOf(landing->time);
    p.canvas.fill({x - p.u(1), rect.y, p.u(2), rect.h}, color::accent, 0);
    const Rect word{x + p.u(6), over_->y + p.u(18), p.u(118), p.u(20)};
    p.canvas.fill(word, color::accent, p.u(radius::small));
    p.label(word, landing->onMain ? "Into the main track" : "Over the movie", Font::Small, color::onAccent, Side::Center);
}

}  // namespace kortavo::ui
