#include "ui/editor_screen.h"

#include <algorithm>
#include <typeinfo>

#include "edit/cuts.h"
#include "edit/gaps.h"
#include "edit/operations.h"
#include "studio/cover.h"
#include "ui/density.h"
#include "ui/panels.h"

namespace kortavo::ui {
namespace {

constexpr std::chrono::milliseconds kCoverWait{300};  // Android takes the window away after half a second; a slow cover is finished out of sight
constexpr float kTransport = 40, kTimeline = 208, kPanelBar = 38;
constexpr float kDeskWidth = 860;  // from here on a computer shows everything at once
constexpr float kPage = 520;  // the settings
constexpr float kZoomStep = 1.25f;

// What a keyframe of the picture holds.
constexpr timeline::Animated timeline::Transform::* kKeyed[] = {&timeline::Transform::x, &timeline::Transform::y, &timeline::Transform::scale, &timeline::Transform::rotation,
                                                                 &timeline::Transform::stretchX, &timeline::Transform::stretchY, &timeline::Transform::slantX, &timeline::Transform::slantY,
                                                                 &timeline::Transform::opacity};

bool isSoundOnly(const timeline::Project& project, const timeline::Clip& clip) { return project.trackOf(clip.id)->kind == timeline::TrackKind::Audio; }

bool hasKeyAt(const timeline::Project& project, const timeline::Clip& clip, Micros local) {
    if (isSoundOnly(project, clip)) return clip.sound.volume.keyAt(local) != nullptr;
    return std::any_of(std::begin(kKeyed), std::end(kKeyed), [&](auto member) { return (clip.look.transform.*member).keyAt(local) != nullptr; });
}

}  // namespace

EditorScreen::EditorScreen(Host& host, std::string id, timeline::Project project)
    : host_(host), session_(host.tools(), std::move(id), std::move(project)), preview_(session_, [this] { open(panels::text(*this, true)); }),
      timeline_(session_, {.addMedia = [this] { open(panels::addMedia(*this)); },
                           .addTo = [this](timeline::TrackKind kind) { addTo(*this, kind); },
                           .openTransition = [this](timeline::ClipId clip) { openTransition(clip); },
                           .openClip =
                               [this] {
                                   const timeline::Clip* clip = session_.selected();
                                   if (clip != nullptr && clip->as<timeline::TextContent>() != nullptr) open(panels::text(*this, true));
                                   if (clip != nullptr && clip->as<timeline::BackdropContent>() != nullptr) open(panels::backdrop(*this));
                                   if (clip != nullptr && clip->as<timeline::GroupContent>() != nullptr) enterGroup(clip->id);
                               },
                           .openMenu = [this](Point at) { openMenu(at); }}),
      tools_(*this), library_(*this), inspector_(*this) {}

void EditorScreen::swapMedia() { open(panels::swapMedia(*this)); }

// ---------------------------------------------------------------- life

void EditorScreen::update() {
    session_.update();
    host_.samples().setGentle(session_.playing());
    if (export_) export_->update();
    for (Stack& stack : stacks_) {
        if (stack.panel && !stack.panel->stillFits()) goBack(stack);
        if (stack.panel) stack.panel->update();
    }
    if (atDesk_) settleDocks();
    if (std::string message = session_.takeMessage(); !message.empty()) host_.say(std::move(message));
}

void EditorScreen::onPause() {
    session_.pause();
    host_.samples().setGentle(false);
    session_.save();
    if (host_.worker().busy() || (export_ && export_->isRunning())) return;  // that goes on, and needs the decoders
    // Android may end a program that is out of sight without another word, so all is done before that.
    studio::makeCover(host_.tools(), host_.background(), session_.id(), session_.whole());
    host_.background().settle(kCoverWait);
    session_.stage().leave();
}

void EditorScreen::onLowMemory() {
    session_.previews().forgetUnseen();
    session_.stage().closeUnseen();
}

void EditorScreen::onGraphicsLost() {
    session_.stage().onGraphicsLost();
    preview_.onGraphicsLost();
}

void EditorScreen::leave() {
    closePanel();
    session_.pause();
    session_.save();
    studio::makeCover(host_.tools(), host_.background(), session_.id(), session_.whole());
    host_.goHome();
}

void EditorScreen::open(std::unique_ptr<Panel> panel) {
    session_.release();
    if (panel->isAboutClip() || !atDesk_) active_ = Dock::Clip;
    typesThere_ = true;
    shownClip_ = session_.selection();
    Stack& stack = active();
    if (stack.panel) {
        stack.panel->onCovered();
        stack.covered.push_back(std::move(stack.panel));
    }
    // One that is there already is not opened over itself: the way back would go round in circles.
    const Panel& opened = *panel;
    const auto same = std::find_if(stack.covered.begin(), stack.covered.end(), [&](const auto& other) {
        const Panel& one = *other;
        return typeid(one) == typeid(opened);
    });
    std::move(same, stack.covered.end(), std::back_inserter(oldPanels_));
    stack.covered.erase(same, stack.covered.end());
    stack.panel = std::move(panel);
}

void EditorScreen::closePanel() { clear(active()); }

void EditorScreen::clear(Stack& stack) {
    session_.release();
    if (stack.panel) oldPanels_.push_back(std::move(stack.panel));
    std::move(stack.covered.begin(), stack.covered.end(), std::back_inserter(oldPanels_));
    stack.covered.clear();
}

bool EditorScreen::canGoBack(const Stack& stack) {
    return std::any_of(stack.covered.begin(), stack.covered.end(), [](const auto& panel) { return panel->stillFits(); });
}

// To the last panel whose clip is still the selected one.
void EditorScreen::goBack(Stack& stack) {
    session_.release();
    if (stack.panel) oldPanels_.push_back(std::move(stack.panel));
    while (!stack.panel && !stack.covered.empty()) {
        std::unique_ptr<Panel> last = std::move(stack.covered.back());
        stack.covered.pop_back();
        if (last->stillFits()) stack.panel = std::move(last);
        else oldPanels_.push_back(std::move(last));
    }
}

const EditorScreen::Stack& EditorScreen::front() const {
    // What draws on the preview from the library lies over its page.
    const Stack& library = stacks_[static_cast<size_t>(Dock::Library)];
    return !library.covered.empty() ? library : stacks_[static_cast<size_t>(Dock::Clip)];
}

// ---------------------------------------------------------------- keys

bool EditorScreen::wantsKeyboard() const {
    const std::unique_ptr<Panel>& panel = stacks_[static_cast<size_t>(active_)].panel;
    return !export_ && !settings_ && !wide_ && (typesThere_ || !atDesk_) && panel && panel->wantsKeyboard();
}

void EditorScreen::onText(std::string_view text) {
    if (wantsKeyboard()) active().panel->onText(text);
}

bool EditorScreen::onKey(Key key) {
    if (export_) {
        if (key == Key::Back && export_->onBack()) oldExport_ = std::move(export_);
        return true;
    }
    if (settings_) {
        if (key == Key::Back) closeSettings();
        return true;
    }
    if (active().panel && (typesThere_ || !atDesk_) && active().panel->onKey(key)) return true;
    // At the end of a text, Delete must not reach the clip.
    if (wantsKeyboard() && key != Key::Back && key != Key::Undo && key != Key::Redo && key != Key::Save) return true;
    switch (key) {
        case Key::Back:
            if (wide_) wide_ = false;
            else if (atDesk_ && typesThere_ && wantsKeyboard()) typesThere_ = false;
            else if (atDesk_ ? canGoBack(active()) : active().panel != nullptr) goBack(active());
            else if (session_.choosing()) session_.stopChoosing();
            else if (session_.selected() != nullptr) session_.select(timeline::ClipId::None);
            else if (session_.inGroup()) session_.leaveGroup();
            else if (!hasMouse_) leave();  // Escape is pressed too easily for that
            break;
        case Key::Space:
            togglePlay();
            break;
        case Key::Undo: session_.undo(); break;
        case Key::Redo: session_.redo(); break;
        case Key::Delete:
        case Key::Backspace:
            if (session_.mayMove(session_.selection())) session_.change([this](timeline::Project& project) { edit::remove(project, session_.selection()); });
            break;
        case Key::Left: session_.seek(session_.playhead() - kSecond / 30); break;
        case Key::Right: session_.seek(session_.playhead() + kSecond / 30); break;
        case Key::Home: session_.seek(0); break;
        case Key::End: session_.seek(session_.project().duration()); break;
        case Key::Split: split(); break;
        case Key::Enter: break;
        default: onShortcut(key); break;
    }
    return true;
}

void EditorScreen::onShortcut(Key key) {
    switch (key) {
        case Key::FarLeft: session_.seek(session_.playhead() - kSecond); break;
        case Key::FarRight: session_.seek(session_.playhead() + kSecond); break;
        case Key::PreviousCut: jump(-1); break;
        case Key::NextCut: jump(1); break;
        case Key::TrimStart: trimToPlayhead(true); break;
        case Key::TrimEnd: trimToPlayhead(false); break;
        case Key::CloseGap: closeGap(); break;
        case Key::Mark: timeline_.toggleMark(); break;
        case Key::Keyframe: toggleKeyframe(); break;
        case Key::Text: addTo(*this, timeline::TrackKind::Text); break;
        case Key::Lock:
            if (!tools_.press(Icon::Unlock)) tools_.press(Icon::Lock);
            break;
        case Key::Duplicate: tools_.press(Icon::Duplicate); break;
        case Key::Group: tools_.press(Icon::Group); break;
        case Key::ChooseAll: chooseAll(); break;
        case Key::Import:
            if (atDesk_) {
                library_.showMedia();
                clear(stack(Dock::Library));
            } else {
                open(panels::addMedia(*this));
            }
            break;
        case Key::Export: exportMovie(); break;
        case Key::Save:
            session_.save();
            session_.say("Saved");
            break;
        case Key::ZoomIn: timeline_.zoom(kZoomStep); break;
        case Key::ZoomOut: timeline_.zoom(1 / kZoomStep); break;
        case Key::Watch: wide_ = !wide_; break;
        case Key::Help:
            active_ = atDesk_ ? Dock::Library : Dock::Clip;
            open(panels::shortcuts(*this));
            break;
        default: break;
    }
}

bool EditorScreen::takeFiles(const std::vector<studio::PickedFile>& files) {
    if (export_ || settings_) host_.say("Close this first, then drop the files again");
    else addMedia(files);
    return true;
}

// ---------------------------------------------------------------- actions

timeline::ClipId EditorScreen::clipHere() const {
    if (session_.selected() != nullptr) return session_.selection();
    for (const timeline::Clip& clip : session_.project().main().clips) {
        if (clip.covers(session_.playhead())) return clip.id;
    }
    return timeline::ClipId::None;
}

void EditorScreen::split() {
    const timeline::ClipId clip = clipHere();
    if (clip == timeline::ClipId::None) return;
    session_.change(edit::Editor::Change([this, clip](timeline::Project& project) { return edit::split(project, clip, session_.playhead()); }));
}

void EditorScreen::trimToPlayhead(bool before) {
    const timeline::ClipId id = clipHere();
    const timeline::Clip* clip = session_.project().clip(id);
    const Micros at = session_.playhead();
    if (clip == nullptr || !session_.mayMove(id)) return;
    if (at <= clip->start || at >= clip->end()) return session_.say("Move the playhead into the clip first");
    session_.pause();
    session_.change([&](timeline::Project& project) { before ? edit::trimStart(project, id, at) : edit::trimEnd(project, id, at); });
    // On the main track what is left moves to where the clip began.
    if (const timeline::Clip* rest = session_.project().clip(id); before && rest != nullptr) session_.seek(rest->start);
}

bool EditorScreen::hasGap() const { return edit::gapBefore(session_.project(), session_.selection()) > 0; }

void EditorScreen::closeGap() {
    if (!hasGap() || !session_.mayMove(session_.selection())) return;
    session_.pause();
    session_.change([this](timeline::Project& project) { edit::closeGap(project, session_.selection()); });
}

void EditorScreen::jump(int direction) {
    const auto cut = edit::nextCut(session_.project(), session_.selection(), session_.playhead(), direction);
    if (!cut) return;
    session_.pause();
    session_.seek(*cut);
}

void EditorScreen::chooseAll() {
    std::vector<timeline::ClipId> all;
    for (const timeline::Track& track : session_.project().tracks) {
        for (const timeline::Clip& clip : track.clips) all.push_back(clip.id);
    }
    if (all.empty()) return;
    closePanel();
    session_.startChoosing(std::move(all));
}

void EditorScreen::exportMovie() {
    if (session_.project().duration() == 0) return session_.say("Add a video or a photo first");
    closePanel();
    session_.pause();
    export_ = std::make_unique<ExportSheet>(host_, session_, [this] { oldExport_ = std::move(export_); });
}

void EditorScreen::togglePlay() {
    if (session_.playing()) session_.pause();
    else session_.play();
}

void EditorScreen::toggleKeyframe() {
    const timeline::Clip* clip = session_.selected();
    if (clip == nullptr) return;
    const Micros local = session_.localTime(*clip);
    const bool on = !hasKeyAt(session_.project(), *clip, local), sound = isSoundOnly(session_.project(), *clip);
    session_.change([&](timeline::Project& project) {
        timeline::Clip& changed = *project.clip(clip->id);
        if (sound) switchKey(changed.sound.volume, local, on);
        else for (const auto member : kKeyed) switchKey(changed.look.transform.*member, local, on);
    });
}

void EditorScreen::enterGroup(timeline::ClipId group) {
    closePanel();
    session_.enterGroup(group);
}

void EditorScreen::openTransition(timeline::ClipId clip) {
    session_.pause();
    session_.select(clip);
    open(panels::transition(*this));
}

void EditorScreen::showSettings() {
    closePanel();
    settings_ = std::make_unique<SettingsView>(host_);
}

// ---------------------------------------------------------------- drawing

// Filters, effects and transitions are shown on the first picture of the movie, as it is now.
void EditorScreen::updateSamples() {
    const std::optional<timeline::FirstPicture> first = timeline::firstPicture(session_.whole());
    const SampledFrom from = first ? SampledFrom{first->asset->id, first->time} : SampledFrom{};
    if (from != sampledFrom_) {
        sampledFrom_ = from;
        sampled_ = nullptr;
    }
    // One that came is kept: a better one would make all samples again.
    if (first && !sampled_) sampled_ = session_.previews().thumbnail(*first->asset, first->time);
    host_.samples().setBase(sampled_);
}

void EditorScreen::draw(Painter& p, const Rect& safe) {
    // The touch map still has handlers of the last frame, but none is called before this one is complete.
    if (!host_.isTouched()) {
        oldPanels_.clear();
        oldExport_.reset();
        oldSettings_.reset();
    }
    updateSamples();
    hasMouse_ = p.view.hasMouse;
    setAtDesk(hasMouse_ && safe.w >= p.u(kDeskWidth) && safe.w > safe.h);
    if (export_) {
        export_->draw(p, safe);
        return;
    }
    if (settings_) {
        drawSettings(p, safe);
        return;
    }
    if (wide_) {
        Rect rest = p.view.screen;
        const Rect transport = safe.inset(0, (safe.h - p.u(kTransport)) / 2).movedBy(0, (safe.h - p.u(kTransport)) / 2);
        session_.stage().inspect({});
        preview_.draw(p, rest, PreviewView::Use::Watch);
        drawTransport(p, transport);
        return;
    }

    if (session_.playing()) p.keepMoving();
    if (atDesk_) return drawAtDesk(p, safe);

    Rect rest = safe;
    const bool landscape = safe.w > safe.h * 1.1f;
    const bool typing = wantsKeyboard();
    if (!typing || safe.h > p.u(420)) drawBar(p, rest.cutTop(p.u(size::bar)));
    const float below = panel() != nullptr ? std::max(p.u(panel()->height()) * densityOf(host_.tools().preferences.get().controls).scale, typing ? 0.0f : p.u(kTimeline + size::toolbar)) : p.u(kTimeline + size::toolbar);
    Rect work = landscape ? rest.cutRight(rest.w * 0.5f) : rest.cutBottom(std::min(below, rest.h * 0.62f));
    drawTransport(p, rest.cutBottom(p.u(kTransport)));
    drawPreview(p, rest);
    if (panel() != nullptr) {
        drawPanel(p, work);
    } else {
        tools_.draw(p, work.cutBottom(p.u(size::toolbar)));
        timeline_.draw(p, work);
    }
}

void EditorScreen::drawPreview(Painter& p, const Rect& rest) {
    using Use = PreviewView::Use;
    Panel* const panel = front().panel.get();
    session_.stage().inspect(panel != nullptr && !session_.showsWhole() ? panel->inspection() : render::Inspection{});
    preview_.draw(p, rest, session_.showsWhole() || (panel != nullptr && panel->leavesLayers()) ? Use::Watch : panel != nullptr && panel->looksClosely() ? Use::CloseUp : Use::Arrange);
    if (panel != nullptr && !session_.playing() && !session_.showsWhole()) {
        const Painter::Clipped clipped = p.clip(rest);
        panel->drawOver(p, preview_.movie());
    }
}

// Inside of a group: the way back out, and what the preview shows.
void EditorScreen::drawGroupBar(Painter& p, Rect rect) {
    const auto leave = [this] {
        closePanel();
        session_.leaveGroup();
    };
    p.iconButton(rect.cutLeft(p.u(size::bar)), Icon::Back, leave);
    rect.cutRight(p.u(8));
    p.button(rect.cutRight(p.u(42)).inset(0, p.u(8)), Icon::Check, "Done", leave, ButtonStyle::Accent);
    p.iconButton(rect.cutRight(p.u(42)), session_.showsWhole() ? Icon::Eye : Icon::EyeOff, [this] {
        session_.showWhole(!session_.showsWhole());
        preview_.repaint();
        session_.say(session_.showsWhole() ? "The preview shows the whole movie" : "The preview shows only this group");
    }, session_.showsWhole() ? color::accent : color::text);
    std::string way = session_.project().name.empty() ? "Project" : session_.project().name;
    const std::vector<const timeline::Clip*> groups = session_.groups();
    if (groups.empty()) return;
    for (size_t i = 0; i + 1 < groups.size(); i++) way += "  \u203A  " + groups[i]->as<timeline::GroupContent>()->name;
    Rect text = rect.inset(0, p.u(7));
    p.label(text.cutTop(text.h * 0.42f), way, Font::Small, color::muted);
    p.label(text, groups.back()->as<timeline::GroupContent>()->name, Font::Body);
}

void EditorScreen::drawBar(Painter& p, Rect rect) {
    if (session_.inGroup()) return drawGroupBar(p, rect);
    p.iconButton(rect.cutLeft(p.u(size::bar)), Icon::Back, [this] { leave(); });
    rect.cutRight(p.u(8));
    p.button(rect.cutRight(p.u(42)), Icon::Export, "Export", [this] { exportMovie(); }, ButtonStyle::Bare);
    p.iconButton(rect.cutRight(p.u(38)), Icon::Settings, [this] { open(panels::utilities(*this)); });
    p.label(rect, session_.project().name);
}

void EditorScreen::closeSettings() { oldSettings_ = std::move(settings_); }

void EditorScreen::drawSettings(Painter& p, Rect rect) {
    p.canvas.fill(p.view.screen, color::background, 0);
    Rect bar = rect.cutTop(p.u(size::bar));
    p.iconButton(bar.cutLeft(p.u(size::bar)), Icon::Back, [this] { closeSettings(); });
    if (rect.w > p.u(kPage)) rect = rect.inset((rect.w - p.u(kPage)) / 2, 0);
    p.label(bar, "Settings", Font::Title);
    settings_->draw(p, rect.inset(p.u(size::gutter), 0));
}

void EditorScreen::drawTransport(Painter& p, Rect rect) {
    const Rect middle = rect;
    rect = rect.inset(p.u(size::gutter), 0);
    const float button = p.u(32);
    const auto right = [&](Icon icon, Painter::Action action, bool enabled = true, Color color = color::text) { p.iconButton(rect.cutRight(button), icon, std::move(action), color, enabled); };
    right(wide_ ? Icon::Shrink : Icon::Expand, [this] { wide_ = !wide_; });
    if (!wide_) {
        right(Icon::Redo, [this] { session_.redo(); }, session_.canRedo());
        right(Icon::Undo, [this] { session_.undo(); }, session_.canUndo());
        if (const timeline::Clip* clip = session_.selected(); clip != nullptr && clip->as<timeline::EffectContent>() == nullptr) {
            const bool on = clip->covers(session_.playhead()) && hasKeyAt(session_.project(), *clip, session_.localTime(*clip));
            right(on ? Icon::KeyframeOn : Icon::Keyframe, [this] { toggleKeyframe(); }, clip->covers(session_.playhead()), on ? color::accent : color::text);
        }
    }
    p.label(rect, preciseClockText(session_.playhead()) + " / " + clockText(session_.project().duration()), Font::Small, color::muted);
    p.onTap(rect.cutLeft(p.u(120)), [this] { panels::goToTime(*this); });

    Rect centre = middle.centered(p.u(44));
    centre = {centre.x - p.u(38), middle.y, centre.w + p.u(76), middle.h};
    if (!wide_ && hasGap()) p.iconButton({centre.x - button, middle.y, button, middle.h}, Icon::CloseGap, [this] { closeGap(); });
    jumpButton(p, centre.cutLeft(p.u(38)), Icon::Previous, -1);
    jumpButton(p, centre.cutRight(p.u(38)), Icon::Next, 1);
    p.iconButton(centre, session_.playing() ? Icon::Pause : Icon::Play, [this] { togglePlay(); }, color::bright);
}

// To the edge of the clip on that side, then to the next cuts; held, to the end of the project on that side.
void EditorScreen::jumpButton(Painter& p, const Rect& rect, Icon icon, int direction) {
    const timeline::Project& project = session_.project();
    const auto cut = edit::nextCut(project, session_.selection(), session_.playhead(), direction);
    p.iconButton(rect, icon, [this, direction] { jump(direction); }, color::text, cut.has_value());
    p.onHold(rect, {.begin = [this, to = direction < 0 ? 0 : project.duration()](Point) {
                        session_.pause();
                        session_.tools().tick();
                        session_.seek(to);
                    }, .move = {}, .end = {}});
}

void EditorScreen::drawPanel(Painter& p, Rect rect) {
    // On a phone, down to where the bar of the system is.
    const bool isLowest = rect.bottom() >= p.view.safe.bottom() - 1;
    p.canvas.fill({rect.x, rect.y, rect.w, isLowest ? p.view.screen.bottom() - rect.y : rect.h}, color::surface, 0);
    p.onTap(rect, {});
    const Painter::Dense dense = p.dense(densityOf(host_.tools().preferences.get().controls));
    rect = rect.inset(p.u(size::gutter), 0);
    Rect bar = rect.cutTop(p.u(kPanelBar));
    const Rect done = bar.cutRight(p.u(34));
    p.iconButton(done, Icon::Check, [this] { closePanel(); }, color::accent);
    if (auto forAll = panel()->forAll()) p.button(bar.cutRight(p.u(58)).inset(0, p.u(5)), "To all", std::move(forAll));
    auto back = panel()->pageBefore();
    if (!back && canGoBack(active())) back = [this] { goBack(active()); };
    if (back) p.iconButton(bar.cutLeft(p.u(34)).movedBy(-p.u(8), 0), Icon::Back, std::move(back));
    p.label(bar, panel()->title(), Font::Body, color::text);
    rect.cutBottom(p.u(6));
    panel()->draw(p, rect);
}

}  // namespace kortavo::ui
