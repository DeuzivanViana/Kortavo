#include "ui/timeline_view.h"

#include <array>
#include <cmath>
#include <cstdio>

#include "audio/mixer.h"
#include "edit/markers.h"
#include "edit/operations.h"
#include "edit/several.h"
#include "edit/points.h"
#include "edit/snapping.h"
#include "timeline/properties.h"
#include "ui/clip_name.h"
#include "ui/throw.h"

namespace kortavo::ui {
namespace {

using timeline::Clip;
using timeline::ClipId;
using timeline::Project;
using timeline::Track;
using timeline::TrackKind;

constexpr float kRuler = 26, kLaneGap = 5, kAddButton = 40;
constexpr float kNearest = 600, kFarthest = 3;     // zoom, units per second
constexpr float kSnapReach = 8;                    // units
constexpr float kMagnetReach = 44;                 // where a finger meets its button
constexpr float kNotch = 48;                       // how far one of a wheel goes
constexpr float kHandle = 13, kHandleReach = 26;
constexpr float kEdge = 44, kEdgeSpeed = 260;      // where a carried clip pushes the time, and how fast at most
constexpr float kAudioName = 15;                   // over the waveform
constexpr float kBarStep = 3, kBar = 1.9f, kBarFloor = 4;  // of the waveform
constexpr float kSilence = 0.01f;                  // 40 dB under the loudest there is
constexpr Color kSoundColor = Color::fromHex(0xB9D6CF);
constexpr Micros kLastFrame = kSecond / 30;
constexpr std::array<double, 12> kSteps{0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300};

Icon iconOf(TrackKind kind) {
    switch (kind) {
        case TrackKind::Main: return Icon::Film;
        case TrackKind::Overlay: return Icon::Overlay;
        case TrackKind::Effect: return Icon::Effect;
        case TrackKind::Text: return Icon::Text;
        case TrackKind::Caption: return Icon::Caption;
        case TrackKind::Audio: return Icon::Music;
    }
    return Icon::Film;
}

std::string_view titleOf(TrackKind kind) {
    switch (kind) {
        case TrackKind::Main: return "MAIN";
        case TrackKind::Overlay: return "OVERLAY";
        case TrackKind::Effect: return "EFFECTS";
        case TrackKind::Text: return "TEXT";
        case TrackKind::Caption: return "CAPTIONS";
        case TrackKind::Audio: return "AUDIO";
    }
    return {};
}

// What a section asks for while it is empty. Nothing: it only shows up with its first clip.
std::string_view invitationOf(TrackKind kind) {
    switch (kind) {
        case TrackKind::Overlay: return "Add an overlay";
        case TrackKind::Text: return "Add a text";
        case TrackKind::Audio: return "Add sound";
        default: return {};
    }
}

std::string lengthText(const Clip& clip) {
    char text[32];
    const auto* media = clip.as<timeline::MediaContent>();
    if (media != nullptr && !media->curve.empty()) std::snprintf(text, sizeof text, "%.1fs  curve", toSeconds(clip.duration));
    else if (media != nullptr && media->speed != 1) std::snprintf(text, sizeof text, "%.1fs  %.2gx", toSeconds(clip.duration), media->speed);
    else std::snprintf(text, sizeof text, "%.1fs", toSeconds(clip.duration));
    return text;
}

}  // namespace

void TimelineView::draw(Painter& p, const Rect& rect, Way way) {
    area_ = rect;
    unit_ = p.view.unit;
    if (const bool fixed = way == Way::Computer; fixed != isFixed_) {
        isFixed_ = fixed;
        lanes_ = {};
        band_.reset();
    }
    placed_.clear();
    if (isFixed_) return drawFixed(p, rect);
    carry(p);
    glide(p);
    const Painter::Clipped clipped = p.clip(rect);
    p.canvas.fill(rect, color::surface, 0);
    noteTouches(p, rect);
    Rect rest = rect;
    const Rect ruler = rest.cutTop(p.u(kRuler));
    drawRuler(p, ruler);
    // A finger would do that by mistake.
    if (p.view.hasMouse) {
        p.onTouch(ruler, [this](Point at) {
            session_.pause();
            glide_ = 0;
            session_.seek(std::max<Micros>(timeAt(at.x), 0));
        });
    }
    drawTracks(p, rest);
    {
        // These go down over all the tracks, but not over the column with their names.
        Rect clips = rect;
        clips.cutLeft(p.u(names()));
        const Painter::Clipped beside = p.clip(clips);
        if (guide_) p.canvas.fill({xOf(*guide_) - p.u(0.5f), rect.y, p.u(1), rect.h}, color::accent, 0);
        drawMarkers(p, clips);
    }
    drawPlayhead(p, rect);
    drawMagnet(p, {rect.x, rect.y, p.u(names()), p.u(kRuler)});
    p.touch.onWheel(rect, Axis::Any, [this](const Wheel& wheel) {
        const float turned = std::abs(wheel.across) > std::abs(wheel.down) ? wheel.across : wheel.down;
        if (wheel.shift) {
            lanes_.at += turned * kNotch * unit_;
            return;
        }
        session_.pause();
        glide_ = 0;
        session_.seek(session_.playhead() + spanOf(turned * kNotch * unit_));
    });
}

void TimelineView::drawMarkers(Painter& p, const Rect& rect) {
    for (const Micros time : session_.project().markers) {
        const float x = xOf(time);
        if (x < rect.x || x > rect.right() + p.u(8)) continue;
        p.canvas.fill({x - p.u(0.6f), rect.y, p.u(1.2f), rect.h}, color::marker, 0);
        p.canvas.fill({x - p.u(3.5f), rect.y, p.u(7), p.u(9)}, color::marker, p.u(2));
        p.onTap({x - p.u(12), rect.y, p.u(24), p.u(kRuler)}, [this, time] {
            session_.pause();
            glide_ = 0;
            session_.seek(time);
        });
    }
}

// Its head is a button that marks this moment, or takes the mark away.
void TimelineView::drawPlayhead(Painter& p, const Rect& rect) {
    if (isFixed_) {
        const float x = xOf(session_.playhead());
        if (x < rect.x - p.u(6) || x > rect.right()) return;
        p.canvas.fill({x - p.u(0.75f), rect.y + p.u(4), p.u(1.5f), rect.h - p.u(4)}, color::bright, 0);
        p.canvas.fill({x - p.u(5), rect.y + p.u(2), p.u(10), p.u(13)}, color::bright, p.u(3));
        return;
    }
    const float x = rect.center().x;
    const bool marked = edit::markerNear(session_.project(), session_.playhead(), spanOf(kSnapReach * unit_)).has_value();
    p.canvas.fill({x - p.u(0.8f), rect.y + p.u(8), p.u(1.6f), rect.h - p.u(8)}, color::bright, p.u(0.8f));
    const Rect head{x - p.u(5.5f), rect.y + p.u(3), p.u(11), p.u(11)};
    p.canvas.fill(head, marked ? color::marker : color::bright, head.h / 2);
    p.icon(head, marked ? Icon::Check : Icon::Add, marked ? color::onPicture : color::background, 8);
    p.onTap({x - p.u(22), rect.y, p.u(44), p.u(kRuler)}, [this] { toggleMark(); });
}

void TimelineView::toggleMark() {
    session_.tools().tick();
    const Micros reach = spanOf(kSnapReach * unit_);
    session_.change([&](timeline::Project& project) { edit::toggleMarker(project, session_.playhead(), reach); });
}

// Over the names of the tracks, where a thumb finds it between two moves.
void TimelineView::drawMagnet(Painter& p, const Rect& rect) {
    const bool on = session_.tools().preferences.get().snapping;
    p.canvas.fill(rect, color::background, 0);
    if (on) p.canvas.fill(rect.inset(p.u(2), p.u(2)), color::accent.withAlpha(0.18f), p.u(radius::small));
    p.icon(rect, Icon::Magnet, on ? color::accent : color::faint, 16);
    p.onTap({rect.x, rect.y, p.u(kMagnetReach), rect.h}, [this] { toggleSnapping(); });
}

void TimelineView::toggleSnapping() {
    session_.tools().tick();
    session_.tools().preferences.change([](storage::Preferences& to) { to.snapping = !to.snapping; });
    session_.say(session_.tools().preferences.get().snapping ? "Clips snap to the playhead and to each other" : "Clips move freely");
}

// ---------------------------------------------------------------- time

void TimelineView::noteTouches(Painter& p, const Rect& rect) {
    p.onTap(rect, [this] {
        glide_ = 0;
        if (!session_.choosing()) session_.select(ClipId::None);
    });
    p.onDrag(rect,
             {.begin = [this](Point) {
                  session_.pause();
                  glide_ = 0;
                  scrubStart_ = session_.playhead();
              },
              .move = [this](Point, Point delta) { session_.seek(scrubStart_ - spanOf(delta.x)); },
              .end = [this](Point velocity) { glide_ = -velocity.x / unit_; }},
             Axis::Across);
    p.touch.onPinch(rect, {.move = [this](const Pinch& pinch) { zoom(pinch.scale); }, .end = {}});
}

// On a computer the playhead stays where it is, when it can be seen.
void TimelineView::zoom(float times) {
    const float x = xOf(session_.playhead());
    const bool isSeen = x >= fixedX() && x <= area_.right();
    const Micros kept = isSeen ? session_.playhead() : shown_;
    perSecond_ = std::clamp(perSecond_ * times, kFarthest, kNearest);
    if (isFixed_ && isSeen) scrollTo(kept - spanOf(x - fixedX()));
}

float TimelineView::nearness() const { return std::log(perSecond_ / kFarthest) / std::log(kNearest / kFarthest); }
void TimelineView::setNearness(float part) { zoom(kFarthest * std::pow(kNearest / kFarthest, std::clamp(part, 0.0f, 1.0f)) / perSecond_); }

void TimelineView::showAll() {
    const auto seconds = static_cast<float>(toSeconds(session_.project().duration()));
    if (seconds <= 0) return;
    perSecond_ = std::clamp((area_.right() - fixedX()) / unit_ * 0.94f / seconds, kFarthest, kNearest);
    shown_ = 0;
}

void TimelineView::glide(Painter& p) {
    if (session_.playing()) glide_ = 0;  // it was thrown, and then set to play
    if (glide_ == 0) return;
    const Micros before = session_.playhead();
    session_.seek(before + spanOf(glide_ * unit_ * p.elapsed));
    glide_ = slowed(glide_, p.elapsed);
    if (p.elapsed > 0 && session_.playhead() == before) glide_ = 0;  // at an end of the movie
    if (glide_ != 0) p.keepMoving();
}

// From one number of the ruler to the next, so that they have room.
Micros TimelineView::rulerStep() const {
    const auto fits = std::find_if(kSteps.begin(), kSteps.end(), [this](double step) { return step * perSecond_ >= 54; });
    return fromSeconds(fits == kSteps.end() ? kSteps.back() : *fits);
}

void TimelineView::drawRuler(Painter& p, const Rect& rect) {
    const Micros step = rulerStep();
    const Micros from = std::max<Micros>(0, timeAt(rect.x) / step - 1) * step, to = timeAt(rect.right());
    for (Micros time = from; time <= to; time += step) {
        const float x = xOf(time);
        const std::string text = step < kSecond ? preciseClockText(time) : clockText(time);
        p.label({x - p.u(30), rect.y, p.u(60), rect.h}, text, Font::Small, color::faint, Side::Center);
        const float middle = x + static_cast<float>(toSeconds(step)) * perSecond_ * unit_ / 2;
        p.canvas.fill({middle - p.u(1), rect.center().y - p.u(1), p.u(2), p.u(2)}, color::line, p.u(1));
    }
}

// ---------------------------------------------------------------- tracks

void TimelineView::drawTracks(Painter& p, const Rect& rect) {
    const Painter::Clipped clipped = p.clip(rect);
    const std::vector<Lane> lanes = lanesIn(rect);
    p.scroll(rect, lanes_, lanes.back().place.bottom() - rect.y + lanes_.at + p.u(10), Axis::Down);
    drawSkeleton(p, rect, lanes);

    // The selected clip comes last, so that its handles lie over its neighbours.
    const Clip* selected = nullptr;
    const Track* selectedTrack = nullptr;
    Rect selectedRect;
    for (const Lane& row : lanes) {
        if (row.track == nullptr) continue;
        const Track& track = *row.track;
        const Rect& lane = row.place;
        for (const Clip& clip : track.clips) {
            const float left = xOf(clip.start), right = xOf(clip.end());
            const Rect place{left, lane.y, std::max(right - left - p.u(track.kind == TrackKind::Main ? 1.5f : 1.0f), p.u(2)), lane.h};
            if (!p.visible(place)) continue;
            placed_.push_back({clip.id, place});
            if (clip.id == session_.selection()) {
                selected = &clip;
                selectedTrack = &track;
                selectedRect = place;
            } else {
                drawClip(p, place, clip, track);
            }
        }
        if (timeline::hasTransitions(track.kind)) drawCuts(p, lane, track);
        if (track.kind != TrackKind::Main) continue;
        mainLane_ = lane;
        const bool empty = track.clips.empty();
        const float end = xOf(track.clips.empty() ? 0 : track.clips.back().end());
        const Rect add{end + p.u(empty ? 0 : 8), lane.y + (lane.h - p.u(kAddButton)) / 2, p.u(empty ? 176 : kAddButton), p.u(kAddButton)};
        if (empty) {
            p.button(add, isFixed_ ? "Drop media here" : "Add media", actions_.addMedia, ButtonStyle::Plain, Icon::Add);
        } else if (p.visible(add) && !isFixed_) {
            p.canvas.fill(add, color::text, p.u(radius::medium));
            p.iconButton(add, Icon::Add, actions_.addMedia, color::background);
        }
    }
    if (selected != nullptr) {
        drawClip(p, selectedRect, *selected, *selectedTrack);
        drawHandles(p, selectedRect, *selected);
    }
    if (isFixed_) drawHeads(p, rect, lanes);
    else drawNames(p, rect, lanes);
}

std::vector<TimelineView::Lane> TimelineView::lanesIn(const Rect& rect) const {
    const std::vector<Track>& tracks = session_.project().tracks;
    std::vector<Lane> lanes;
    float y = rect.y + kLaneGap * unit_ - lanes_.at + stackTop_;
    const auto add = [&](TrackKind kind, const Track* track) {
        const bool first = lanes.empty() || lanes.back().kind != kind;
        lanes.push_back({kind, track, first, {rect.x, y, rect.w, laneHeight(kind) * unit_}});
        y = lanes.back().place.bottom() + kLaneGap * unit_;
    };
    // What lies over the others stands above them, as in other programs for computers, and sound below.
    if (isFixed_) {
        for (const TrackKind kind : {TrackKind::Caption, TrackKind::Text, TrackKind::Effect, TrackKind::Overlay, TrackKind::Main}) {
            for (auto track = tracks.rbegin(); track != tracks.rend(); ++track) {
                if (track->kind == kind) add(kind, &*track);
            }
        }
        for (const Track& track : tracks) {
            if (track.kind == TrackKind::Audio) add(track.kind, &track);
        }
        return lanes;
    }
    // In the order of the tracks, with a place for each section that invites and has none.
    for (const TrackKind kind : {TrackKind::Main, TrackKind::Overlay, TrackKind::Effect, TrackKind::Text, TrackKind::Caption, TrackKind::Audio}) {
        bool any = false;
        for (const Track& track : tracks) {
            if (track.kind != kind) continue;
            add(kind, &track);
            any = true;
        }
        if (!any && !tracks.front().clips.empty() && !invitationOf(kind).empty()) add(kind, nullptr);
    }
    return lanes;
}

// Behind the clips: a strip for each track in the color of its kind, a line between the sections, seconds as soft lines,
// and shade where there is no movie.
void TimelineView::drawSkeleton(Painter& p, const Rect& rect, const std::vector<Lane>& lanes) {
    const Micros end = session_.project().duration();
    const float from = std::clamp(xOf(0), rect.x, rect.right()), to = std::clamp(xOf(end), from, rect.right());
    for (const Lane& lane : lanes) {
        if (lane.first && &lane != &lanes.front()) p.canvas.fill({rect.x, lane.place.y - p.u(kLaneGap / 2 + 0.5f), rect.w, p.u(1)}, color::line.withAlpha(0.7f), 0);
        if (!p.visible(lane.place)) continue;
        p.canvas.fill(lane.place, colorOf(lane.kind).withAlpha(0.14f), 0);
        if (to > from) p.canvas.fill({from, lane.place.y, to - from, lane.place.h}, colorOf(lane.kind).withAlpha(0.2f), 0);
        // Before the movie begins there is room for the name.
        if (const float room = from - rect.x - p.u(names() + 14); lane.first && room > p.u(56) && !isFixed_) {
            p.label({rect.x + p.u(names() + 6), lane.place.y, room, lane.place.h}, titleOf(lane.kind), Font::Small, color::faint, Side::Right);
        }
        if (lane.track != nullptr) continue;
        const Rect place{std::max(from, rect.x + p.u(names() + 8)), lane.place.y, p.u(190), lane.place.h};
        Rect words = place;
        const Rect plus = words.cutLeft(p.u(18));
        p.icon(plus, Icon::Add, color::faint, 14);
        words.cutLeft(p.u(4));
        p.label(words, invitationOf(lane.kind), Font::Small, color::faint);
        // Only the plus adds: the words lie where fingers pass to move through the movie.
        p.onTap(plus.inset(-p.u(8), 0), [this, kind = lane.kind] { actions_.addTo(kind); });
    }
    const Micros step = rulerStep();
    for (Micros time = std::max<Micros>(0, timeAt(rect.x) / step) * step; time <= timeAt(rect.right()); time += step) {
        p.canvas.fill({xOf(time) - p.u(0.4f), rect.y, p.u(0.8f), rect.h}, color::line.withAlpha(0.35f), 0);
    }
}

// At the left, over the clips that pass below: what each section is, and whether its track is seen and heard.
void TimelineView::drawNames(Painter& p, const Rect& rect, const std::vector<Lane>& lanes) {
    const Rect rail{rect.x, rect.y, p.u(names()), rect.h};
    p.canvas.fill(rail, color::background.withAlpha(0.96f), 0);
    p.canvas.fill({rail.right(), rail.y, p.u(1), rail.h}, color::line.withAlpha(0.7f), 0);
    for (const Lane& lane : lanes) {
        const Rect place{rail.x, lane.place.y, rail.w, lane.place.h};
        if (!p.visible(place)) continue;
        p.canvas.fill({place.x, place.y, p.u(2.5f), place.h}, colorOf(lane.kind).withAlpha(lane.track == nullptr ? 0.5f : 1), 0);
        const bool off = lane.track != nullptr && (lane.kind == TrackKind::Audio ? lane.track->muted : lane.track->hidden);
        const Icon icon = !off ? iconOf(lane.kind) : lane.kind == TrackKind::Audio ? Icon::Mute : Icon::EyeOff;
        p.icon(place.movedBy(p.u(1), 0), icon, off ? color::danger : lane.track == nullptr ? color::faint : color::muted, 16);
        if (lane.track == nullptr) {
            p.onTap(place, {});
            continue;
        }
        const bool locked = lane.track->locked;
        p.icon({place.right() - p.u(12), place.bottom() - p.u(13), p.u(11), p.u(11)}, locked ? Icon::Lock : Icon::Unlock, locked ? color::accent : color::faint, 10);
        // Of the main track there is nothing to hide, so a tap is enough to lock it.
        if (lane.kind == TrackKind::Main) {
            p.onTap(place, [this, id = lane.track->id] { toggleLock(id); });
            continue;
        }
        p.onHold(place, {.begin = [this, id = lane.track->id](Point) { toggleLock(id); }, .move = {}, .end = {}});
        p.onTap(place, [this, id = lane.track->id] {
            toggleSeen(id);
        });
    }
}

// Heard, for one of sound.
void TimelineView::toggleSeen(timeline::TrackId id) {
    session_.change([id](timeline::Project& project) {
        const auto track = std::find_if(project.tracks.begin(), project.tracks.end(), [id](const Track& one) { return one.id == id; });
        if (track == project.tracks.end()) return;
        bool& off = track->kind == TrackKind::Audio ? track->muted : track->hidden;
        off = !off;
    });
}

// No finger moves the clips of a locked track.
void TimelineView::toggleLock(timeline::TrackId id) {
    bool locked = false;
    session_.change([&](timeline::Project& project) {
        const auto track = std::find_if(project.tracks.begin(), project.tracks.end(), [id](const Track& one) { return one.id == id; });
        if (track != project.tracks.end()) locked = track->locked = !track->locked;
    });
    session_.tools().tick();
    session_.say(locked ? "Track locked: its clips stay where they are" : "Track unlocked");
}

void TimelineView::drawClip(Painter& p, const Rect& rect, const Clip& clip, const Track& track) {
    const Color base = colorOf(track.kind);
    p.canvas.fill(rect, base, p.u(radius::small));
    {
        const Painter::Clipped clipped = p.clip(rect);
        const auto* media = clip.as<timeline::MediaContent>();
        const timeline::Asset* asset = media == nullptr ? nullptr : session_.project().asset(media->asset);
        if (asset != nullptr && track.kind != TrackKind::Audio) drawPictures(p, rect, clip, *asset);
        if (asset != nullptr && track.kind == TrackKind::Audio) drawWaveform(p, rect, clip, *asset);
        const Rect inner = rect.inset(p.u(7), 0);
        const float seen = std::max(inner.x, area_.x + p.u(names() + 6));  // the name stays while its clip is on the screen
        const bool pictures = track.kind == TrackKind::Main || track.kind == TrackKind::Overlay;
        const Rect line{seen, rect.y, inner.right() - seen, pictures ? p.u(17) : track.kind == TrackKind::Audio ? p.u(kAudioName) : rect.h};
        const bool selected = clip.id == session_.selection();
        if (line.w > p.u(14)) {
            const std::string text = asset != nullptr && isFixed_ ? nameOf(session_.project(), clip) + "   " + lengthText(clip)
                                     : asset != nullptr && (pictures || selected) ? lengthText(clip) : nameOf(session_.project(), clip);
            if (pictures) {
                const float width = std::min(p.canvas.textWidth(Font::Small, text) + p.u(8), line.w);
                p.canvas.fill({line.x - p.u(4), line.y + p.u(2), width, p.u(15)}, color::dim, p.u(4));
            }
            p.label(line.movedBy(0, pictures ? p.u(1) : 0), text, Font::Small, color::onPicture);
        }
        if (track.hidden || (track.muted && track.kind == TrackKind::Audio)) p.canvas.fill(rect, color::dim, 0);
    }
    if (clip.as<timeline::GroupContent>() != nullptr) p.canvas.outline(rect.inset(p.u(1), p.u(1)), color::key, p.u(radius::small), p.u(1.2f));
    if (track.locked || clip.locked) {
        const float side = p.u(14);
        const Rect mark{std::min(rect.right(), area_.right()) - side - p.u(3), rect.bottom() - side - p.u(2), side, side};
        if (mark.x > std::max(rect.x, area_.x + p.u(names()))) {
            p.canvas.fill(mark, color::dim, p.u(4));
            p.icon(mark, Icon::Lock, color::onPicture, 11);
        }
    }
    if (session_.choosing()) return drawChoice(p, rect, clip, track.kind == TrackKind::Main);
    p.onTap(rect, [this, id = clip.id, adds = p.view.addsToChoice] {
        glide_ = 0;
        const ClipId before = session_.selection();
        if (adds && before != id) return session_.startChoosing(before == ClipId::None ? std::vector{id} : std::vector{before, id});
        session_.select(id);
        if (before == id) actions_.openClip();
    });
    if (isFixed_) {
        p.touch.onMenu(rect, [this, id = clip.id](Point at) {
            session_.select(id);
            actions_.openMenu(at);
        });
    }
    noteCarry(p, rect, clip, track.kind == TrackKind::Main);
}

// Held, a clip follows the finger, and while several are chosen all of them do.
void TimelineView::noteCarry(Painter& p, const Rect& rect, const Clip& clip, bool onMain) {
    const Drag carrying{.begin = [this, id = clip.id, onMain, start = clip.start](Point at) {
                        session_.pause();
                        const bool together = session_.choosing();
                        if (together && !session_.isChosen(id)) session_.toggleChosen(id);
                        if (!together) session_.select(id);
                        if (!session_.mayMove(id)) return;
                        session_.tools().tick();
                        carried_ = Carried{id, session_.project().trackOf(id)->id, onMain, together, timeAt(at.x) - start, at.y, at};
                    },
                    .move = [this](Point at, Point) {
                        if (!carried_) return;
                        carried_->finger = at;
                        moveCarried();
                    },
                    .end = [this](Point) {
                        carried_.reset();
                        guide_.reset();
                        session_.release();
                    }};
    p.onHold(rect, carrying);
    // A mouse has the wheel to move through the movie, so there is no need to wait.
    if (p.view.hasMouse) p.onDrag(rect, carrying);
}

// While several are chosen a tap takes a clip in or out.
void TimelineView::drawChoice(Painter& p, const Rect& rect, const Clip& clip, bool onMain) {
    const ClipId id = clip.id;
    const bool on = session_.isChosen(id);
    if (on) p.canvas.outline(rect, color::accent, p.u(radius::small), p.u(2));
    else p.canvas.fill(rect, color::dim, p.u(radius::small));
    const float side = p.u(15);
    const Rect mark{std::max(rect.x, area_.x + p.u(names())) + p.u(5), rect.bottom() - side - p.u(4), side, side};
    if (mark.right() < rect.right()) {
        p.canvas.fill(mark, on ? color::accent : color::dim, side / 2);
        p.canvas.outline(mark, color::onPicture, side / 2, p.u(1));
        if (on) p.icon(mark, Icon::Check, color::onAccent, 11);
    }
    p.onTap(rect, [this, id, ends = isFixed_ && !p.view.addsToChoice] {
        glide_ = 0;
        if (!ends) return session_.toggleChosen(id);
        session_.stopChoosing();
        session_.select(id);
    });
    noteCarry(p, rect, clip, onMain);
}

void TimelineView::drawPictures(Painter& p, const Rect& rect, const Clip& clip, const timeline::Asset& asset) {
    const float width = std::max(rect.h * static_cast<float>(asset.width) / static_cast<float>(std::max(asset.height, 1)), rect.h * 0.4f);
    const auto& media = *clip.as<timeline::MediaContent>();
    const int first = std::max(0, static_cast<int>((area_.x - rect.x) / width));
    for (int i = first; rect.x + static_cast<float>(i) * width < std::min(rect.right(), area_.right()); i++) {
        const Rect tile{rect.x + static_cast<float>(i) * width, rect.y, width + 1, rect.h};
        const Micros local = spanOf((static_cast<float>(i) + 0.5f) * width);
        const Micros time = asset.kind == timeline::AssetKind::Image ? 0 : timeline::sourceTimeAt(media, std::min(local, clip.duration));
        if (const auto picture = session_.previews().thumbnail(asset, time)) p.canvas.picture(picture, tile, 0);
    }
}

// Bars that stand on the floor of the clip, under its name: the average in full color, and over it, pale, the loudest
// moment. Silence is a row of dots, and what is not known yet stays empty.
void TimelineView::drawWaveform(Painter& p, const Rect& rect, const Clip& clip, const timeline::Asset& asset) {
    const auto& media = *clip.as<timeline::MediaContent>();
    const Rect seen = rect.intersected(area_);
    const auto sourceAt = [&](float x) { return timeline::sourceTimeAt(media, std::clamp<Micros>(spanOf(x - rect.x), 0, clip.duration)); };
    // With what comes into view next, so that it is there by then.
    const auto waveform = session_.previews().waveform(asset, sourceAt(seen.x - area_.w), sourceAt(seen.right() + area_.w));
    const float step = p.u(kBarStep), floor = rect.bottom() - p.u(kBarFloor), room = floor - rect.y - p.u(kAudioName), dot = p.u(1.5f);
    const auto bar = [&](float x, float height, Color color) { p.canvas.fill({x, floor - height, p.u(kBar), height}, color, p.u(kBar / 2)); };
    for (float x = rect.x + std::floor((seen.x - rect.x) / step) * step; x < seen.right(); x += step) {
        const auto loud = waveform->between(sourceAt(x), sourceAt(x + step));
        if (!loud) continue;
        const float gain = clip.sound.muted ? 0 : audio::gainAt(clip, spanOf(x + step / 2 - rect.x));
        // The root lifts what is quiet, which the ear hears better than a straight scale would show.
        const auto heightOf = [&](float value) { return std::sqrt(std::min(value * gain, 1.0f)) * room; };
        if (loud->peak * gain < kSilence) {
            bar(x, dot, kSoundColor.withAlpha(0.45f));
            continue;
        }
        bar(x, std::max(heightOf(loud->peak), dot), kSoundColor.withAlpha(0.4f));
        bar(x, std::max(heightOf(loud->level), dot), kSoundColor);
    }
    for (const Micros beat : clip.sound.beats) {
        const float x = rect.x + static_cast<float>(timeline::localTimeOf(media, static_cast<double>(beat)) / static_cast<double>(kSecond)) * perSecond_ * unit_;
        if (x >= seen.x && x < seen.right()) p.canvas.fill({x - p.u(2), rect.bottom() - p.u(5), p.u(4), p.u(4)}, color::key, p.u(2));
    }
}

void TimelineView::drawKeyframes(Painter& p, const Rect& rect, const Clip& clip) {
    const auto mark = [&](Micros at) {
        const float x = xOf(clip.start + at);
        if (x >= area_.x && x <= area_.right()) p.icon({x - p.u(6), rect.center().y - p.u(6), p.u(12), p.u(12)}, Icon::KeyframeOn, color::key, 12);
    };
    for (const timeline::Property& property : timeline::properties()) {
        if (!property.fits(clip)) continue;
        for (const timeline::Keyframe& key : property.of(clip)->keys()) mark(key.at);
    }
    if (const auto* shape = clip.as<timeline::ShapeContent>()) {
        for (const Micros at : edit::keyTimes(shape->path)) mark(at);
    }
    if (clip.look.mask.shape == timeline::MaskShape::Free) {
        for (const Micros at : edit::keyTimes(clip.look.mask.path)) mark(at);
    }
}

void TimelineView::drawHandles(Painter& p, const Rect& rect, const Clip& clip) {
    p.canvas.outline(rect.inset(-p.u(1), -p.u(1)), color::bright, p.u(radius::small), p.u(2));
    drawKeyframes(p, rect, clip);
    if (session_.project().isLocked(clip.id)) return;
    for (const bool atStart : {true, false}) {
        const float width = p.u(kHandle), reach = p.u(kHandleReach), edge = atStart ? rect.x : rect.right();
        const Rect handle{atStart ? edge - width : edge, rect.y - p.u(1), width, rect.h + p.u(2)};
        p.canvas.fill(handle, color::bright, p.u(4));
        const float mark = std::min(p.u(14), rect.h * 0.5f);
        p.canvas.fill({handle.center().x - p.u(0.9f), rect.center().y - mark / 2, p.u(1.8f), mark}, color::faint, p.u(0.9f));
        const Rect touch{atStart ? edge - reach : edge - reach * 0.25f, rect.y, reach * 1.25f, rect.h};
        p.onDrag(touch,
                 {.begin = [this, atStart, id = clip.id](Point) {
                      session_.pause();
                      const Clip* c = session_.project().clip(id);
                      if (c == nullptr) return;
                      session_.select(id);
                      trimmed_ = Trimmed{id, atStart, atStart ? c->start : c->end(), c->end(), isFixed_ ? shown_ : session_.playhead()};
                  },
                  .move = [this](Point, Point delta) {
                      if (trimmed_) trim(trimmed_->edge + spanOf(delta.x));
                  },
                  .end = [this](Point) { endTrim(); }},
                 Axis::Across);
    }
}

void TimelineView::drawCuts(Painter& p, const Rect& lane, const Track& track) {
    const float side = p.u(track.kind == TrackKind::Main ? 20 : 16);
    for (const Clip& clip : track.clips) {
        const Clip* next = timeline::nextTo(track, clip);
        if (next == nullptr) continue;
        const float narrowest = static_cast<float>(toSeconds(std::min(clip.duration, next->duration))) * perSecond_;
        const Rect mark{xOf(clip.end()) - side / 2, lane.center().y - side / 2, side, side};
        if (narrowest < 34 || !p.visible(mark)) continue;
        const bool on = !clip.transition.id.empty();
        p.canvas.fill(mark, on ? color::key : color::onPicture, p.u(5));
        p.icon(mark, on ? Icon::Transition : Icon::Add, kDark.background, track.kind == TrackKind::Main ? 13 : 11);
        p.onTap(mark.inset(-p.u(5), -p.u(8)), [this, id = clip.id] { actions_.openTransition(id); });
    }
}

// ---------------------------------------------------------------- moving a clip

void TimelineView::carry(Painter& p) {
    if (!carried_) return;
    // Near a side of the screen, the time moves along.
    const float edge = p.u(kEdge), left = carried_->finger.x - (isFixed_ ? fixedX() : area_.x), right = area_.right() - carried_->finger.x;
    float push = 0;
    if (left < edge) push = -(1 - std::max(left, 0.0f) / edge);
    if (right < edge) push = 1 - std::max(right, 0.0f) / edge;
    if (push == 0) return;
    const Micros by = spanOf(push * p.u(kEdgeSpeed) * p.elapsed);
    if (isFixed_) scrollTo(shown_ + by);
    else session_.seek(session_.playhead() + by);
    moveCarried();
    p.keepMoving();
}

void TimelineView::moveCarried() {
    const ClipId id = carried_->clip;
    const Micros under = timeAt(carried_->finger.x);
    if (carried_->withChosen) return moveChosen(under);
    if (carried_->onMain) {
        session_.drag([&](timeline::Project& project) {
            edit::reorder(project, id, under);
            return Status::success();
        });
        return;
    }
    const Track* track = session_.project().trackOf(id);
    const Clip* clip = session_.project().clip(id);
    if (track == nullptr || clip == nullptr) return;
    const Micros start = startOfCarried(session_.project(), *clip, under);
    const int down = static_cast<int>(std::lround((carried_->finger.y - carried_->startY) / ((laneHeight(track->kind) + kLaneGap) * unit_)));
    const int lanes = isFixed_ && track->kind != TrackKind::Audio ? -down : down;
    session_.drag([&](timeline::Project& project) {
        edit::moveTo(project, id, start, lanes);
        return Status::success();
    });
}

Micros TimelineView::startOfCarried(const Project& project, const Clip& clip, Micros under) {
    const edit::Snap snap = edit::snapMoved(project, clip, carried_->home, session_.playhead(), std::max<Micros>(under - carried_->grab, 0), snapReach());
    showGuide(snap.target);
    return snap.time;
}

void TimelineView::moveChosen(Micros under) {
    const ClipId id = carried_->clip;
    const Clip* clip = session_.project().clip(id);
    if (clip == nullptr) return;
    std::vector<ClipId> clips = session_.chosen();
    std::erase_if(clips, [this](ClipId one) { return session_.project().isLocked(one); });
    Micros start = under;
    if (!carried_->onMain) {
        // Those that go along are nothing to stick to.
        Project others = session_.project();
        for (Track& track : others.tracks) std::erase_if(track.clips, [&](const Clip& one) { return one.id != id && std::find(clips.begin(), clips.end(), one.id) != clips.end(); });
        start = startOfCarried(others, *clip, under);
    }
    session_.drag([&](Project& project) {
        edit::moveTogether(project, clips, id, start);
        return Status::success();
    });
}

void TimelineView::trim(Micros at) {
    const ClipId id = trimmed_->clip;
    const Track* track = session_.project().trackOf(id);
    if (track == nullptr) return;
    // The start of a main clip never moves on the timeline, so there is nothing for it to stick to.
    const bool closesUp = track->kind == TrackKind::Main && trimmed_->atStart;
    const edit::Snap snap = closesUp ? edit::Snap{at, std::nullopt} : edit::snap(edit::snapTargets(session_.project(), id, session_.playhead()), at, snapReach());
    session_.drag([&](timeline::Project& project) {
        if (trimmed_->atStart) edit::trimStart(project, id, snap.time);
        else edit::trimEnd(project, id, snap.time);
        return Status::success();
    });
    const Clip* clip = session_.project().clip(id);
    if (clip == nullptr) return;
    // On the main track everything after the clip moves up to it. It looks right when the end stays where it was.
    if (closesUp) trimmed_->anchor = isFixed_ ? shown_ + clip->end() - trimmed_->end : std::max<Micros>(session_.playhead() + clip->end() - trimmed_->end, 0);
    showGuide(snap.target);
    session_.lookAt(trimmed_->atStart ? clip->start : std::max(clip->end() - kLastFrame, clip->start));
}

void TimelineView::endTrim() {
    if (!trimmed_) return;
    const Micros anchor = trimmed_->anchor;
    trimmed_.reset();
    guide_.reset();
    session_.release();
    session_.lookAt(std::nullopt);
    if (isFixed_) scrollTo(anchor);
    else session_.seek(anchor);
}

Micros TimelineView::snapReach() const { return session_.tools().preferences.get().snapping ? spanOf(kSnapReach * unit_) : 0; }

void TimelineView::showGuide(std::optional<Micros> target) {
    if (target && guide_ != target) session_.tools().tick();
    guide_ = target;
}

}  // namespace kortavo::ui
