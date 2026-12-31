// The editor in a wide window of a computer: what can be added at the left, the player in the middle, everything about the
// clip at the right, and the timeline below them.
#include <algorithm>
#include <cmath>

#include "ui/density.h"
#include "ui/editor_screen.h"
#include "ui/panels.h"
#include "ui/tools.h"

namespace kortavo::ui {
namespace {

constexpr float kTop = 44, kGap = 6, kTitle = 36, kLibraryTabs = 68, kTransport = 44, kEditBar = 40;
constexpr float kLibrary = 410, kLeastLibrary = 300, kInspector = 340, kLeastInspector = 270, kLeastPlayer = 260;
constexpr float kLeastTimeline = 150, kLeastAbove = 250;
constexpr float kButton = 34, kZoomBar = 104;

// The parts lie on the background as cards.
void card(Painter& p, const Rect& rect) { p.canvas.fill(rect, color::surface, p.u(radius::medium)); }

void separator(Painter& p, Rect& rect) {
    const Rect line = rect.cutLeft(p.u(13));
    p.canvas.fill({line.center().x, line.y + line.h * 0.28f, p.u(1), line.h * 0.44f}, color::line, 0);
}

}  // namespace

// The panels of a phone and of a computer do not lie in the same places, so none stays when one becomes the other.
void EditorScreen::setAtDesk(bool on) {
    if (on == atDesk_) return;
    atDesk_ = on;
    for (Stack& stack : stacks_) clear(stack);
    active_ = Dock::Clip;
    typesThere_ = false;
    carriedFiles_.reset();
    if (on) settleDocks();
}

// The library always shows a page, and a selected clip has one of its own.
void EditorScreen::settleDocks() {
    const Dock active = active_;
    const bool types = typesThere_;
    if (session_.selection() != shownClip_) clear(stack(Dock::Clip));
    shownClip_ = session_.selection();
    if (!stack(Dock::Library).panel) {
        active_ = Dock::Library;
        open(library_.open());
    }
    if (!stack(Dock::Clip).panel && session_.selected() != nullptr && !session_.choosing()) {
        active_ = Dock::Clip;
        inspector_.open();
    }
    active_ = active;
    typesThere_ = types;
}

// Whatever is touched in what is drawn until the returned object goes belongs to this dock, or to none.
TouchMap::Part EditorScreen::use(Painter& p, std::optional<Dock> dock) {
    return p.touch.part([this, dock] {
        active_ = dock.value_or(Dock::Clip);
        typesThere_ = dock.has_value();
    });
}

void EditorScreen::drawAtDesk(Painter& p, Rect rest) {
    const float gap = p.u(kGap);
    drawTopBar(p, rest.cutTop(p.u(kTop)));
    rest = rest.inset(gap, 0);
    rest.cutBottom(gap);

    const float most = std::max(rest.h - p.u(kLeastAbove), p.u(kLeastTimeline));
    const Rect timeline = rest.cutBottom(std::clamp(timelineHeight_ > 0 ? p.u(timelineHeight_) : rest.h * 0.42f, p.u(kLeastTimeline), most));
    rest.cutBottom(gap);
    const auto widthOf = [&](float pulled, float usual, float least, float other) {
        return std::clamp(p.u(pulled > 0 ? pulled : usual), p.u(least), std::max(rest.w - other - p.u(kLeastPlayer) - 2 * gap, p.u(least)));
    };
    // A small window takes something of each.
    const float part = std::min(rest.w / p.u(1240), 1.0f);
    const float inspectorWidth = widthOf(inspectorWidth_, kInspector * part, kLeastInspector, p.u(kLeastLibrary));
    const float libraryWidth = widthOf(libraryWidth_, kLibrary * part, kLeastLibrary, inspectorWidth);
    const Rect library = rest.cutLeft(libraryWidth), inspector = rest.cutRight(inspectorWidth);
    const Rect player = rest.inset(gap, 0);

    drawTimeline(p, timeline);
    drawPlayer(p, player);
    drawLibrary(p, library);
    drawInspector(p, inspector);
    drawSplitters(p, library, inspector, timeline);
    drawCarried(p);
}

void EditorScreen::drawSplitters(Painter& p, const Rect& library, const Rect& inspector, const Rect& timeline) {
    const float gap = p.u(kGap), unit = p.u(1);
    const auto splitter = [&](const Rect& rect, Axis axis, float now, float EditorScreen::* size, float sign) {
        if (p.hovered(rect)) p.canvas.fill(axis == Axis::Across ? rect.inset(gap / 2 - unit, 0) : rect.inset(0, gap / 2 - unit), color::accent, unit);
        p.onDrag(rect, {.begin = {}, .move = [this, now, size, sign, unit, axis](Point, Point delta) { this->*size = std::max((now + sign * (axis == Axis::Across ? delta.x : delta.y)) / unit, 1.0f); }, .end = {}});
    };
    splitter({library.right(), library.y, gap, library.h}, Axis::Across, library.w, &EditorScreen::libraryWidth_, 1);
    splitter({inspector.x - gap, inspector.y, gap, inspector.h}, Axis::Across, inspector.w, &EditorScreen::inspectorWidth_, -1);
    splitter({timeline.x, timeline.y - gap, timeline.w, gap}, Axis::Down, timeline.h, &EditorScreen::timelineHeight_, -1);
}

// ---------------------------------------------------------------- the top

void EditorScreen::drawTopBar(Painter& p, Rect rect) {
    const auto part = use(p, Dock::Library);
    const Rect whole = rect;
    rect = rect.inset(p.u(kGap + 2), 0);
    p.tool(rect.cutLeft(p.u(36)), Icon::Home, "All projects", [this] { leave(); });
    const Rect menu = rect.cutLeft(p.u(96));
    p.button(menu.inset(p.u(2), p.u(7)), "Menu", [this, menu] { host_.ask(panels::projectMenu(*this, {menu.x, menu.bottom()})); }, ButtonStyle::Plain, Icon::Menu);

    p.button(rect.cutRight(p.u(100)).inset(0, p.u(7)), "Export", [this] { exportMovie(); }, ButtonStyle::Accent, Icon::Export);
    rect.cutRight(p.u(8));
    p.button(rect.cutRight(p.u(112)).inset(0, p.u(7)), "Shortcuts", [this] { onShortcut(Key::Help); }, ButtonStyle::Plain, Icon::Keyboard);

    const Rect middle = Rect{whole.center().x - p.u(180), whole.y, p.u(360), whole.h}.intersected(rect);
    if (!session_.inGroup()) return p.label(middle, session_.project().name, Font::Body, color::text, Side::Center);
    // The way into the group, and back out.
    std::string way = session_.whole().name;
    for (const timeline::Clip* group : session_.groups()) way += "  \u203A  " + group->as<timeline::GroupContent>()->name;
    Rect line = middle;
    p.button(line.cutRight(p.u(72)).inset(0, p.u(7)), "Done", [this] {
        clear(stack(Dock::Clip));
        session_.leaveGroup();
    }, ButtonStyle::Accent);
    p.tool(line.cutRight(p.u(kButton)), session_.showsWhole() ? Icon::Eye : Icon::EyeOff, session_.showsWhole() ? "Show only this group" : "Show the whole movie", [this] {
        session_.showWhole(!session_.showsWhole());
        preview_.repaint();
    }, true, session_.showsWhole());
    p.label(line, way, Font::Body, color::text, Side::Center);
}

// ---------------------------------------------------------------- the left and the right

void EditorScreen::drawLibrary(Painter& p, Rect rect) {
    const auto part = use(p, Dock::Library);
    card(p, rect);
    p.onTap(rect, {});
    library_.drawTabs(p, rect.cutLeft(p.u(kLibraryTabs)).inset(0, p.u(4)), [this] { clear(stack(Dock::Library)); });
    p.canvas.fill({rect.x, rect.y, p.u(1), rect.h}, color::line, 0);
    rect.cutTop(p.u(8));
    drawStack(p, rect, Dock::Library, stack(Dock::Library).covered.empty());
}

void EditorScreen::drawInspector(Painter& p, Rect rect) {
    const auto part = use(p, Dock::Clip);
    card(p, rect);
    p.onTap(rect, {});
    const bool isAboutClip = session_.selected() != nullptr && !session_.choosing();
    if (isAboutClip) {
        inspector_.drawTabs(p, rect.cutTop(p.u(Inspector::kTabs)));
    } else {
        const Rect title = rect.cutTop(p.u(kTitle)).inset(p.u(size::gutter), 0);
        p.label(title, session_.choosing() ? "Several clips" : "Details", Font::Body);
        p.canvas.fill({rect.x, rect.y, rect.w, p.u(1)}, color::line, 0);
        rect.cutTop(p.u(4));
    }
    if (stack(Dock::Clip).panel) return drawStack(p, rect, Dock::Clip, isAboutClip && stack(Dock::Clip).covered.empty());
    if (session_.choosing()) return inspector_.drawChoice(p, rect);
    if (!isAboutClip) inspector_.drawProject(p, rect);
}

// A panel in its dock. The tabs above a page already say what it is.
void EditorScreen::drawStack(Painter& p, Rect rect, Dock dock, bool isPage) {
    Stack& stack = this->stack(dock);
    if (!stack.panel) return;
    const Painter::Clipped clipped = p.clip(rect);
    const Painter::Dense dense = p.dense(densityOf(host_.tools().preferences.get().controls));
    rect = rect.inset(p.u(size::gutter), 0);
    auto back = stack.panel->pageBefore();
    auto forAll = stack.panel->forAll();
    if (!back && canGoBack(stack)) back = [this, dock] { goBack(this->stack(dock)); };
    if (!isPage || back || forAll) {
        Rect bar = rect.cutTop(p.u(kTitle));
        if (!isPage && !back) back = [this, dock] { clear(this->stack(dock)); };
        if (forAll) p.button(bar.cutRight(p.u(64)).inset(0, p.u(5)), "To all", std::move(forAll));
        if (back) p.iconButton(bar.cutLeft(p.u(30)).movedBy(-p.u(6), 0), Icon::Back, std::move(back));
        p.label(bar, stack.panel->title());
    }
    rect.cutBottom(p.u(8));
    stack.panel->draw(p, rect);
}

// ---------------------------------------------------------------- the player

void EditorScreen::drawPlayer(Painter& p, Rect rect) {
    const auto part = use(p, std::nullopt);
    card(p, rect);
    p.onTap(rect, {});
    const Rect title = rect.cutTop(p.u(kTitle));
    p.label(title.inset(p.u(size::gutter), 0), "Player", Font::Body, color::muted);
    Rect bar = rect.cutBottom(p.u(kTransport)).inset(p.u(size::gutter), 0);
    drawPreview(p, rect.inset(p.u(4), 0));

    // In the middle, unless the buttons at the right are in the way.
    const float half = p.u(62), widest = bar.right() - p.u(kButton + 56) - half;
    const Rect middle{std::min(bar.center().x, widest) - half, bar.y, 2 * half, bar.h};
    p.tool(bar.cutRight(p.u(kButton)), Icon::Expand, "Only the movie", [this] { wide_ = true; });
    const timeline::Canvas& canvas = session_.project().canvas;
    const Rect format = bar.cutRight(p.u(56));
    p.button(format.inset(p.u(3), p.u(9)), std::to_string(canvas.ratioWidth) + ":" + std::to_string(canvas.ratioHeight), [this] {
        active_ = Dock::Library;
        open(panels::canvas(*this));
    });
    const Rect time = bar.cutLeft(std::max(middle.x - bar.x - p.u(4), 0.0f));
    const std::string now = preciseClockText(session_.playhead());
    p.label(time, now, Font::Body, color::accent);
    Rect length = time;
    length.cutLeft(p.canvas.textWidth(Font::Body, now));
    if (length.w >= p.u(44)) p.label(length, " / " + clockText(session_.project().duration()), Font::Body, color::muted);
    p.onTap(time, [this] { panels::goToTime(*this); });

    Rect buttons = middle;
    jumpButton(p, buttons.cutLeft(p.u(38)), Icon::Previous, -1);
    jumpButton(p, buttons.cutRight(p.u(38)), Icon::Next, 1);
    p.iconButton(buttons, session_.playing() ? Icon::Pause : Icon::Play, [this] { togglePlay(); }, color::bright);
}

// ---------------------------------------------------------------- the timeline

void EditorScreen::drawTimeline(Painter& p, Rect rect) {
    const auto part = use(p, std::nullopt);
    card(p, rect);
    drawEditBar(p, rect.cutTop(p.u(kEditBar)));
    p.canvas.fill({rect.x, rect.y, rect.w, p.u(1)}, color::line, 0);
    rect.cutTop(p.u(1));
    rect.cutBottom(p.u(4));
    timeline_.draw(p, rect, TimelineView::Way::Computer);
}

void EditorScreen::drawEditBar(Painter& p, Rect rect) {
    p.onTap(rect, {});
    rect = rect.inset(p.u(6), 0);
    const timeline::Clip* clip = session_.selected();
    const bool has = clip != nullptr || session_.choosing(), here = clipHere() != timeline::ClipId::None;
    const auto left = [&](Icon icon, std::string_view name, Painter::Action action, bool enabled = true, bool on = false) { p.tool(rect.cutLeft(p.u(kButton)), icon, name, std::move(action), enabled, on); };
    left(Icon::Undo, "Undo  (Ctrl Z)", [this] { session_.undo(); }, session_.canUndo());
    left(Icon::Redo, "Redo  (Ctrl Shift Z)", [this] { session_.redo(); }, session_.canRedo());
    separator(p, rect);
    left(Icon::Split, "Split  (X)", [this] { split(); }, here);
    left(Icon::TrimStart, "Cut away what is before  (Q)", [this] { trimToPlayhead(true); }, here);
    left(Icon::TrimEnd, "Cut away what is after  (W)", [this] { trimToPlayhead(false); }, here);
    left(Icon::CloseGap, "Move back to the clip before  (G)", [this] { closeGap(); }, hasGap());
    left(Icon::Delete, "Delete  (Del)", [this] { onKey(Key::Delete); }, has);
    separator(p, rect);
    left(Icon::Duplicate, "Duplicate  (Ctrl D)", [this] { onShortcut(Key::Duplicate); }, has);
    const bool isLocked = clip != nullptr && session_.project().isLocked(clip->id);
    left(isLocked ? Icon::Lock : Icon::Unlock, "Lock  (L)", [this] { onShortcut(Key::Lock); }, has, isLocked);
    left(Icon::Keyframe, "Keyframe  (K)", [this] { toggleKeyframe(); }, clip != nullptr && clip->as<timeline::EffectContent>() == nullptr && clip->covers(session_.playhead()));
    left(Icon::Bookmark, "Mark this moment  (M)", [this] { timeline_.toggleMark(); });
    const Rect more = rect.cutLeft(p.u(kButton));
    p.tool(more, Icon::More, "All tools of this clip", [this, more] { openMenu({more.x, more.bottom()}); }, clip != nullptr);

    p.tool(rect.cutRight(p.u(kButton)), Icon::Fit, "Show all of the movie", [this] { timeline_.showAll(); });
    p.tool(rect.cutRight(p.u(kButton)), Icon::ZoomIn, "Closer  (+)", [this] { onShortcut(Key::ZoomIn); });
    const Rect zoom = rect.cutRight(p.u(kZoomBar)), groove = zoom.inset(p.u(6), zoom.h / 2 - p.u(1.5f));
    p.canvas.fill(groove, color::line, groove.h / 2);
    const float knob = p.u(12), at = groove.x + groove.w * timeline_.nearness();
    p.canvas.fill({groove.x, groove.y, at - groove.x, groove.h}, color::accent, groove.h / 2);
    p.canvas.fill({at - knob / 2, zoom.center().y - knob / 2, knob, knob}, color::bright, knob / 2);
    const auto set = [this, groove](Point where) { timeline_.setNearness((where.x - groove.x) / groove.w); };
    p.onTouch(zoom, set);
    p.onDrag(zoom, {.begin = set, .move = [set](Point where, Point) { set(where); }, .end = {}});
    p.tool(rect.cutRight(p.u(kButton)), Icon::ZoomOut, "Further  (\u2212)", [this] { onShortcut(Key::ZoomOut); });
    rect.cutRight(p.u(8));
    const bool linked = session_.project().linked, snaps = host_.tools().preferences.get().snapping;
    p.tool(rect.cutRight(p.u(kButton)), linked ? Icon::Link : Icon::Unlink, "What lies over a main clip moves with it", [this, linked] { session_.change([linked](timeline::Project& project) { project.linked = !linked; }); }, true, linked);
    p.tool(rect.cutRight(p.u(kButton)), Icon::Magnet, "Clips snap to each other", [this] { timeline_.toggleSnapping(); }, true, snaps);
}

// What is done at once with the selected clip; the pages at the right have the rest.
void EditorScreen::openMenu(Point at) {
    std::vector<Dialog::Choice> choices;
    for (const Tool* tool : toolsFor(session_)) {
        if (tool->section == Section::Action) choices.push_back({std::string(tool->label), tool->icon, [this, tool] { tool->run(*this); }});
    }
    choices.push_back({"Delete", Icon::Delete, [this] { removeSelected(*this); }, true});
    Dialog menu = Dialog::menu({}, std::move(choices));
    menu.at = at;
    host_.ask(std::move(menu));
}

// ---------------------------------------------------------------- from the library to the timeline

void EditorScreen::carryFiles(std::shared_ptr<const Pixels> picture, Point at) {
    if (!atDesk_) return;
    carriedFiles_ = CarriedFiles{std::move(picture), at};
    timeline_.setCarrying(at);
}

bool EditorScreen::dropFiles(std::vector<studio::PickedFile> files) {
    timeline_.setCarrying(std::nullopt);
    const auto carried = std::exchange(carriedFiles_, std::nullopt);
    const auto landing = carried ? timeline_.landingAt(carried->at) : std::nullopt;
    if (!landing || files.empty()) return false;
    session_.pause();
    session_.seek(landing->time);
    studio::importFiles(session_, host_.worker(), std::move(files), landing->onMain ? studio::ImportAs::Main : studio::ImportAs::Overlay);
    return true;
}

void EditorScreen::drawCarried(Painter& p) {
    if (!carriedFiles_) return;
    const Rect box{carriedFiles_->at.x - p.u(36), carriedFiles_->at.y - p.u(36), p.u(72), p.u(72)};
    if (carriedFiles_->picture) p.canvas.picture(carriedFiles_->picture, box, p.u(radius::small));
    else p.canvas.fill(box, color::raised, p.u(radius::small));
    p.canvas.outline(box, color::accent, p.u(radius::small), p.u(2));
}

}  // namespace kortavo::ui
