#include "ui/tool_bar.h"

#include <algorithm>
#include <span>

#include "edit/groups.h"
#include "edit/operations.h"
#include "edit/several.h"
#include "studio/importer.h"
#include "studio/leveling.h"
#include "studio/reversal.h"
#include "studio/silence.h"
#include "ui/panels.h"
#include "ui/tools.h"

namespace kortavo::ui {

// The selected clip, as the conditions below see it.
struct Selected {
    const timeline::Project& project;
    const timeline::Clip& clip;
    timeline::TrackKind track;
    bool canPaste = false;  // the look of another clip was copied

    const timeline::Asset* asset() const {
        const auto* media = clip.as<timeline::MediaContent>();
        return media == nullptr ? nullptr : project.asset(media->asset);
    }
    bool isMedia() const { return clip.as<timeline::MediaContent>() != nullptr; }
    bool isVideo() const { return asset() != nullptr && asset()->kind == timeline::AssetKind::Video && track != timeline::TrackKind::Audio; }
    bool isMoving() const { return asset() != nullptr && asset()->kind != timeline::AssetKind::Image && !clip.as<timeline::MediaContent>()->frozen; }
    bool isText() const { return clip.as<timeline::TextContent>() != nullptr; }
    bool isEffect() const { return clip.as<timeline::EffectContent>() != nullptr; }
    bool isBody() const { return clip.as<timeline::ModelContent>() != nullptr; }
    bool isCamera() const { return clip.as<timeline::CameraContent>() != nullptr; }
    bool isGroup() const { return clip.as<timeline::GroupContent>() != nullptr; }
    bool isPicture() const { return track != timeline::TrackKind::Audio && !isEffect() && !isCamera(); }
    bool isHeard() const { return timeline::makesSound(project, clip); }
    bool hasLook() const { return track != timeline::TrackKind::Audio && !isCamera(); }
};

namespace {

using studio::ImportAs;
using studio::PickKind;
using studio::Session;
using timeline::Clip;
using timeline::Project;
using timeline::TrackKind;

constexpr float kButton = 60;
constexpr Micros kNewClip = 3 * kSecond, kFreeze = 2 * kSecond;

// ---------------------------------------------------------------- what the buttons do

void pickInto(Desk& desk, PickKind kind, ImportAs as) {
    Session& session = desk.session();
    session.pause();
    session.tools().phone.pick(kind, as != ImportAs::Replacement && as != ImportAs::Skin, [&session, &worker = desk.host().worker(), as, life = session.life()](std::vector<studio::PickedFile> files) {
        if (!life.expired()) studio::importFiles(session, worker, std::move(files), as);
    });
}

// Adds a clip at the playhead, selects it and opens the panel for it.
void add(Desk& desk, timeline::Content content, const std::function<void(Clip&)>& prepare, panels::PanelPtr (*panel)(Desk&)) {
    Session& session = desk.session();
    timeline::ClipId added = timeline::ClipId::None;
    session.pause();
    session.change([&](Project& project) {
        added = edit::addClip(project, std::move(content), session.playhead(), kNewClip);
        if (prepare) prepare(*project.clip(added));
    });
    session.select(added);
    desk.open(panel(desk));
}

template <panels::PanelPtr (*make)(Desk&)>
void openPanel(Desk& desk) {
    desk.open(make(desk));
}

// One for the whole movie, or the one there is at the playhead: two cannot look at once.
void addCamera(Desk& desk) {
    Session& session = desk.session();
    session.pause();
    const Project& project = session.project();
    timeline::ClipId camera = timeline::ClipId::None;
    for (const timeline::Track& track : project.tracks) {
        const Clip* clip = project.clipAt(track, session.playhead());
        if (clip != nullptr && clip->as<timeline::CameraContent>() != nullptr) camera = clip->id;
    }
    if (camera == timeline::ClipId::None) session.change([&](Project& changed) { camera = edit::addClip(changed, timeline::CameraContent{}, 0, std::max(changed.duration(), kNewClip)); });
    session.select(camera);
    desk.open(panels::camera(desk));
}

void selectUnderPlayhead(Desk& desk) {
    Session& session = desk.session();
    const Project& project = session.project();
    const Clip* clip = project.clipAt(project.main(), std::min(session.playhead(), std::max<Micros>(project.duration() - 1, 0)));
    if (clip != nullptr) session.select(clip->id);
}

void split(Desk& desk) {
    Session& session = desk.session();
    timeline::ClipId right = timeline::ClipId::None;
    if (session.change(edit::Editor::Change([&](Project& project) { return edit::split(project, session.selection(), session.playhead(), &right); }))) session.select(right);
}

void freeze(Desk& desk) {
    Session& session = desk.session();
    timeline::ClipId still = timeline::ClipId::None;
    if (session.change(edit::Editor::Change([&](Project& project) { return edit::freezeFrame(project, session.selection(), session.playhead(), kFreeze, &still); }))) session.select(still);
}

void detach(Desk& desk) {
    Session& session = desk.session();
    timeline::ClipId sound = timeline::ClipId::None;
    if (session.change(edit::Editor::Change([&](Project& project) { return edit::detachAudio(project, session.selection(), &sound); }))) session.select(sound);
}

template <Status (*operation)(Project&, timeline::ClipId)>
void apply(Desk& desk) {
    Session& session = desk.session();
    session.change(edit::Editor::Change([&](Project& project) { return operation(project, session.selection()); }));
}

// The same for what takes the clip to another place.
template <Status (*operation)(Project&, timeline::ClipId)>
void displace(Desk& desk) {
    if (desk.session().mayMove(desk.session().selection())) apply<operation>(desk);
}

void toggleLock(Desk& desk) {
    Session& session = desk.session();
    const timeline::ClipId id = session.selection();
    const bool lock = !session.project().isLocked(id), wholeTrack = !lock && session.project().trackOf(id)->locked;
    session.change([&](Project& project) {
        project.clip(id)->locked = lock;
        if (wholeTrack) project.trackOf(id)->locked = false;
    });
    session.say(lock ? "Locked: it stays as it lies until you unlock it" : wholeTrack ? "The whole track is unlocked" : "Unlocked");
}

// For this clip alone, whatever the project does.
void toggleFollow(Desk& desk) {
    Session& session = desk.session();
    const timeline::ClipId id = session.selection();
    const bool follow = !session.project().follows(id);
    session.change([&](Project& project) { project.clip(id)->follow = follow ? timeline::Follow::Always : timeline::Follow::Never; });
    const bool over = session.project().clipAt(session.project().main(), session.project().clip(id)->start) != nullptr;
    session.say(!follow ? "It stays where it is when main clips move" : over ? "It moves with the main clip under it" : "It moves with a main clip once it lies over one");
}

void duplicate(Desk& desk) {
    Session& session = desk.session();
    timeline::ClipId copy = timeline::ClipId::None;
    session.change([&](Project& project) { copy = edit::duplicate(project, session.selection()); });
    session.select(copy);
}

void remove(Desk& desk) {
    Session& session = desk.session();
    if (!session.mayMove(session.selection())) return;
    session.change([&](Project& project) { edit::remove(project, session.selection()); });
}

// The whole track of the clip, out of sight or silent.
void toggleTrack(Desk& desk) {
    Session& session = desk.session();
    session.change([&](Project& project) {
        timeline::Track* track = project.trackOf(session.selection());
        if (track == nullptr) return;
        if (track->kind == TrackKind::Audio) track->muted = !track->muted;
        else track->hidden = !track->hidden;
    });
}

void toggleLink(Desk& desk) {
    Session& session = desk.session();
    session.change([](Project& project) { project.linked = !project.linked; });
    session.say(session.project().linked ? "What lies over a main clip moves with it" : "Main clips now move alone");
}

void copyLook(Desk& desk) {
    Session& session = desk.session();
    session.copyLook(*session.selected());
    session.say("Copied. Select another clip, or several, and tap Paste look");
}

void pasteLook(Desk& desk) {
    Session& session = desk.session();
    if (!session.copiedLook()) return session.say("Select one clip and tap Copy look first");
    if (session.targets().empty()) return session.say("Tap the clips that shall get the look first");
    desk.open(panels::pasteLook(desk));
}

// ---------------------------------------------------------------- several clips, and groups

void choose(Desk& desk) {
    Session& session = desk.session();
    const timeline::ClipId first = session.selection();
    session.startChoosing(first == timeline::ClipId::None ? std::vector<timeline::ClipId>{} : std::vector{first});
    session.say("Tap clips to choose them. Hold one of them to move all");
}

void rename(Desk& desk) {
    const Clip* clip = desk.session().selected();
    const auto* group = clip == nullptr ? nullptr : clip->as<timeline::GroupContent>();
    if (group == nullptr) return;
    desk.host().ask(Dialog::prompt("Name of the group", group->name, "Rename", [&session = desk.session(), life = desk.session().life(), id = clip->id](const std::string& name) {
        if (!life.expired() && !name.empty()) session.change([&](Project& project) { edit::renameGroup(project, id, name); });
    }));
}

void makeGroup(Desk& desk) {
    Session& session = desk.session();
    const std::vector<timeline::ClipId> clips = session.chosen();
    if (clips.empty()) return session.say("Tap the layers that belong together first");
    timeline::ClipId made = timeline::ClipId::None;
    if (!session.change(edit::Editor::Change([&](Project& project) { return edit::makeGroup(project, clips, edit::nextGroupName(session.whole()), &made); }))) return;
    session.stopChoosing();
    session.select(made);
    const Clip& group = *session.selected();
    if (timeline::durationOf(group.as<timeline::GroupContent>()->tracks) > group.duration) session.say("Some layers reach beyond the main clips: make the group longer to see all of them");
    else session.say("Tap the group again to go into it");
}

void removeChosen(Desk& desk) {
    Session& session = desk.session();
    std::vector<timeline::ClipId> clips = session.chosen();
    const size_t locked = std::erase_if(clips, [&](timeline::ClipId id) { return session.project().isLocked(id); });
    session.change([&](Project& project) {
        for (const timeline::ClipId id : clips) edit::remove(project, id);
    });
    session.stopChoosing();
    if (locked > 0) session.say("Locked layers were kept");
}

void openLevels(Desk& desk) {
    if (desk.session().chosen().empty()) return desk.session().say("Tap the clips first");
    desk.open(panels::levels(desk));
}

void duplicateChosen(Desk& desk) {
    Session& session = desk.session();
    if (session.chosen().empty()) return session.say("Tap the clips first");
    std::vector<timeline::ClipId> copies;
    session.change([&](Project& project) { copies = edit::duplicateTogether(project, session.chosen()); });
    session.startChoosing(copies);
    session.say("The copies are chosen now. Hold one to move all of them");
}

// Unlocks when there is none left to lock.
void lockChosen(Desk& desk) {
    Session& session = desk.session();
    const std::vector<timeline::ClipId>& clips = session.chosen();
    if (clips.empty()) return session.say("Tap the clips first");
    const bool lock = !std::all_of(clips.begin(), clips.end(), [&](timeline::ClipId id) { return session.project().clip(id)->locked; });
    session.change([&](Project& project) { edit::lockTogether(project, clips, lock); });
    session.say(lock ? "Locked: they stay as they lie until you unlock them" : "Unlocked");
}

void chooseWhere(Desk& desk, bool atPlayhead) {
    Session& session = desk.session();
    std::vector<timeline::ClipId> clips;
    for (const timeline::Track& track : session.project().tracks) {
        for (const Clip& clip : track.clips) {
            if (!atPlayhead || clip.covers(session.playhead())) clips.push_back(clip.id);
        }
    }
    session.startChoosing(std::move(clips));
}

panels::PanelPtr writeText(Desk& desk) { return panels::text(desk, true); }
panels::PanelPtr styleText(Desk& desk) { return panels::text(desk, false); }

// ---------------------------------------------------------------- the tables

constexpr Tool kProjectTools[] = {
    {Icon::Edit, "Edit", nullptr, selectUnderPlayhead},
    {Icon::Ratio, "Format", nullptr, openPanel<panels::canvas>},
    {Icon::Media, "Media", nullptr, openPanel<panels::addMedia>},
    {Icon::Overlay, "Overlay", nullptr, openPanel<panels::addOverlay>},
    {Icon::Music, "Audio", nullptr, [](Desk& desk) { pickInto(desk, PickKind::Sounds, ImportAs::Sound); }},
    {Icon::Beat, "Auto beat", nullptr, openPanel<panels::rhythm>},
    {Icon::Text, "Text", nullptr, [](Desk& desk) { add(desk, timeline::TextContent{.text = panels::kNewText, .style = {.shadow = 0.05f}, .karaoke = {}, .words = {}}, nullptr, writeText); }},
    {Icon::Caption, "Captions", nullptr, openPanel<panels::captions>},
    {Icon::Voice, "Voice", nullptr, openPanel<panels::voice>},
    {Icon::Sticker, "Shapes", nullptr, openPanel<panels::shapes>},
    {Icon::Body, "3D", nullptr, openPanel<panels::bodies>},
    {Icon::Camera, "Camera", nullptr, addCamera},
    {Icon::Effect, "Effects", nullptr, [](Desk& desk) { add(desk, timeline::EffectContent{}, nullptr, panels::effect); }},
    {Icon::Filter, "Filters", nullptr, [](Desk& desk) { add(desk, timeline::EffectContent{}, nullptr, panels::filter); }},
    {Icon::Adjust, "Adjust", nullptr, [](Desk& desk) { add(desk, timeline::EffectContent{}, nullptr, panels::adjust); }},
    {Icon::Background, "Backgrounds", nullptr, openPanel<panels::backdrops>},
    {Icon::Select, "Select", nullptr, choose},
    {Icon::Link, "Link", nullptr, toggleLink},
    {Icon::Settings, "Utilities", nullptr, openPanel<panels::utilities>},
};

// Delete is not here: it always stands at the right, wherever the others are scrolled to.
constexpr Tool kClipTools[] = {
    {Icon::Enter, "Open", [](const Selected& s) { return s.isGroup(); }, [](Desk& desk) { desk.session().enterGroup(desk.session().selection()); }},
    {Icon::Edit, "Rename", [](const Selected& s) { return s.isGroup(); }, rename},
    {Icon::Ungroup, "Ungroup", [](const Selected& s) { return s.isGroup(); }, apply<edit::ungroup>},
    {Icon::Split, "Split", nullptr, split},
    {Icon::Transform, "Transform", [](const Selected& s) { return s.isPicture(); }, openPanel<panels::transform>, Section::Basic},
    // The icon is what it is now, the word what a tap does.
    {Icon::Unlock, "Lock", [](const Selected& s) { return !s.project.isLocked(s.clip.id); }, toggleLock},
    {Icon::Lock, "Unlock", [](const Selected& s) { return s.project.isLocked(s.clip.id); }, toggleLock},
    {Icon::Link, "Link", [](const Selected& s) { return s.track != TrackKind::Main && !s.project.follows(s.clip.id); }, toggleFollow},
    {Icon::Unlink, "Unlink", [](const Selected& s) { return s.project.follows(s.clip.id); }, toggleFollow},
    {Icon::Select, "Select", nullptr, choose, Section::Phone},
    {Icon::Brush, "Copy look", [](const Selected& s) { return s.hasLook(); }, copyLook},
    {Icon::Paste, "Paste look", [](const Selected& s) { return s.canPaste; }, pasteLook},
    {Icon::Edit, "Write", [](const Selected& s) { return s.isText(); }, openPanel<writeText>, Section::Basic},
    {Icon::Style, "Style", [](const Selected& s) { return s.isText(); }, openPanel<styleText>, Section::Phone},
    {Icon::Speed, "Speed", [](const Selected& s) { return s.isMedia() && s.asset() != nullptr && s.asset()->kind != timeline::AssetKind::Image; }, openPanel<panels::speed>, Section::Motion},
    {Icon::Reverse, "Reverse", [](const Selected& s) { return s.isMoving(); }, [](Desk& desk) { studio::reverseClip(desk.session(), desk.host().worker()); }},
    {Icon::Steady, "Stabilize", [](const Selected& s) { return s.isMoving() && s.isVideo(); }, openPanel<panels::steady>, Section::Motion},
    {Icon::Track, "Track", [](const Selected& s) { return s.isMoving() && s.isVideo(); }, [](Desk& desk) { desk.open(panels::target(desk, desk.session().selection())); }, Section::Motion},
    {Icon::Volume, "Volume", [](const Selected& s) { return s.isHeard() || (s.isMedia() && s.asset() != nullptr && s.asset()->hasAudio); }, openPanel<panels::volume>, Section::Sound},
    {Icon::Level, "Level", [](const Selected& s) { return s.isMedia() && s.asset() != nullptr && s.asset()->hasAudio; }, [](Desk& desk) { studio::levelVolume(desk.session(), desk.host().worker()); }},
    {Icon::CleanVoice, "Clean voice", [](const Selected& s) { return s.isMedia() && s.asset() != nullptr && s.asset()->hasAudio; }, openPanel<panels::cleanVoice>, Section::Sound},
    {Icon::Beat, "Auto beat", [](const Selected& s) { return s.track == TrackKind::Audio || s.isMedia() || s.isGroup(); }, openPanel<panels::rhythm>, Section::Sound},
    {Icon::Caption, "Captions", [](const Selected& s) { return s.isHeard(); }, openPanel<panels::captions>, Section::Sound},
    {Icon::Split, "Cut silences", [](const Selected& s) { return s.isHeard(); }, [](Desk& desk) { studio::cutSilences(desk.session(), desk.host().worker(), desk.session().selection()); }},
    {Icon::Sticker, "Shape", [](const Selected& s) { return s.clip.as<timeline::ShapeContent>() != nullptr; }, openPanel<panels::shape>, Section::Basic},
    {Icon::Background, "Background", [](const Selected& s) { return s.clip.as<timeline::BackdropContent>() != nullptr; }, openPanel<panels::backdrop>, Section::Basic},
    {Icon::Body, "Body", [](const Selected& s) { return s.isBody(); }, openPanel<panels::body>, Section::Basic},
    {Icon::Camera, "Camera", [](const Selected& s) { return s.isCamera(); }, openPanel<panels::camera>, Section::Basic},
    {Icon::Points, "Points", [](const Selected& s) { return s.isText() || s.clip.as<timeline::ShapeContent>() != nullptr; }, panels::editPoints},
    {Icon::Keyframe, "Keyframes", nullptr, openPanel<panels::keyframes>, Section::Motion},
    {Icon::Animation, "Animation", [](const Selected& s) { return s.isPicture(); }, openPanel<panels::animation>, Section::Motion},
    {Icon::Effect, "Effects", [](const Selected& s) { return s.hasLook(); }, openPanel<panels::effect>, Section::Look},
    {Icon::Filter, "Filters", [](const Selected& s) { return s.hasLook() && !s.isText(); }, openPanel<panels::filter>, Section::Look},
    {Icon::Adjust, "Adjust", [](const Selected& s) { return s.hasLook() && !s.isText(); }, openPanel<panels::adjust>, Section::Look},
    {Icon::Pin, "Pin to", [](const Selected& s) { return s.isPicture() && s.track != TrackKind::Main; }, openPanel<panels::follow>, Section::Motion},
    {Icon::Scene, "3D space", [](const Selected& s) { return s.isPicture() && s.track != TrackKind::Caption; }, openPanel<panels::scene>, Section::Motion},
    {Icon::Solid, "3D volume", [](const Selected& s) { return s.isPicture() && !s.isBody(); }, openPanel<panels::solid>, Section::Look},
    {Icon::Crop, "Crop", [](const Selected& s) { return s.isMedia() && s.isPicture(); }, openPanel<panels::crop>, Section::Basic},
    {Icon::Mask, "Mask", [](const Selected& s) { return s.isPicture() && !s.isText() && !s.isBody(); }, openPanel<panels::mask>, Section::Basic},
    {Icon::Person, "Cut out", [](const Selected& s) { return s.isMedia() && s.isPicture(); }, openPanel<panels::cutOut>, Section::Basic},
    {Icon::Key, "Green screen", [](const Selected& s) { return (s.isMedia() || s.isGroup()) && s.isPicture(); }, openPanel<panels::chromaKey>, Section::Basic},
    {Icon::Blend, "Blend", [](const Selected& s) { return s.isPicture(); }, openPanel<panels::blend>, Section::Basic},
    {Icon::Replace, "Replace", [](const Selected& s) { return s.isMedia() && s.isPicture(); }, openPanel<panels::replaceMedia>},
    {Icon::Freeze, "Freeze", [](const Selected& s) { return s.isVideo(); }, freeze},
    {Icon::Detach, "Take sound", [](const Selected& s) { return s.isVideo() && s.isHeard(); }, detach},
    {Icon::Lift, "To overlay", [](const Selected& s) { return s.track == TrackKind::Main && s.isPicture(); }, displace<edit::liftToOverlay>},
    {Icon::Drop, "To main", [](const Selected& s) { return s.track == TrackKind::Overlay && s.isPicture(); }, displace<edit::dropToMain>},
    {Icon::Duplicate, "Duplicate", nullptr, duplicate},
    {Icon::EyeOff, "Track", [](const Selected& s) { return s.track != TrackKind::Main; }, toggleTrack},
};

// While several clips are chosen.
constexpr Tool kChoiceTools[] = {
    {Icon::Group, "Group", nullptr, makeGroup},
    {Icon::Duplicate, "Duplicate", nullptr, duplicateChosen},
    {Icon::Paste, "Paste look", nullptr, pasteLook},
    {Icon::Sliders, "Levels", nullptr, openLevels},
    {Icon::Lock, "Lock", nullptr, lockChosen},
    {Icon::Select, "All", nullptr, [](Desk& desk) { chooseWhere(desk, false); }},
    {Icon::Split, "Here", nullptr, [](Desk& desk) { chooseWhere(desk, true); }},
    {Icon::Delete, "Delete", nullptr, removeChosen},
};

}  // namespace

void importFiles(Desk& desk, ImportAs as) { pickInto(desk, PickKind::Visuals, as); }
void addBodies(Desk& desk) { pickInto(desk, PickKind::Bodies, ImportAs::Body); }
void dressBody(Desk& desk) { pickInto(desk, PickKind::Visuals, ImportAs::Skin); }

void addTo(Desk& desk, TrackKind kind) {
    const std::string_view name = kind == TrackKind::Overlay ? "Overlay" : kind == TrackKind::Text ? "Text" : kind == TrackKind::Audio ? "Audio" : "Media";
    for (const Tool& tool : kProjectTools) {
        if (tool.label == name) return tool.run(desk);
    }
}

std::vector<const Tool*> toolsFor(const Session& session) {
    const Clip* clip = session.selected();
    std::vector<const Tool*> tools;
    if (session.choosing()) {
        for (const Tool& tool : kChoiceTools) tools.push_back(&tool);
    } else if (clip == nullptr) {
        for (const Tool& tool : kProjectTools) tools.push_back(&tool);
    } else {
        const TrackKind track = session.project().trackOf(clip->id)->kind;
        const bool hasLook = track != TrackKind::Audio && clip->as<timeline::CameraContent>() == nullptr;
        const Selected selected{session.project(), *clip, track, hasLook && session.copiedLook().has_value()};
        for (const Tool& tool : kClipTools) {
            if (tool.fits == nullptr || tool.fits(selected)) tools.push_back(&tool);
        }
    }
    return tools;
}

void removeSelected(Desk& desk) { remove(desk); }

bool pressTool(Desk& desk, Icon icon) {
    const std::vector<const Tool*> tools = toolsFor(desk.session());
    const auto found = std::find_if(tools.begin(), tools.end(), [icon](const Tool* tool) { return tool->icon == icon; });
    if (found == tools.end()) return false;
    (*found)->run(desk);
    return true;
}

bool ToolBar::press(Icon icon) { return pressTool(desk_, icon); }

void ToolBar::draw(Painter& p, const Rect& rect) {
    const Session& session = desk_.session();
    const Clip* clip = session.selected();
    p.canvas.fill(rect, color::background, 0);

    const std::vector<const Tool*> tools = toolsFor(session);
    Rect rest = rect;
    if (session.choosing()) {
        const Rect back = rest.cutLeft(p.u(38));
        p.canvas.fill(back.inset(p.u(5), p.u(9)), color::raised, p.u(radius::small));
        p.iconButton(back, Icon::Close, [this] { desk_.session().stopChoosing(); });
        const std::string count = std::to_string(session.chosen().size()) + " chosen";
        p.label(rest.cutRight(p.u(84)), count, Font::Body, color::muted, Side::Center);
    } else if (clip != nullptr) {
        const Rect back = rest.cutLeft(p.u(38));
        p.canvas.fill(back.inset(p.u(5), p.u(9)), color::raised, p.u(radius::small));
        p.iconButton(back, Icon::Back, [this] { desk_.session().select(timeline::ClipId::None); });
        drawTool(p, rest.cutRight(p.u(kButton)), Icon::Delete, "Delete", color::danger, [this] { remove(desk_); });
        p.canvas.fill({rest.right(), rest.y + p.u(12), p.u(1), rest.h - p.u(24)}, color::line, 0);
    }
    const Painter::Clipped clipped = p.clip(rest);
    Scroll& scroll = session.choosing() ? choosing_ : clip == nullptr ? project_ : clips_[{session.project().trackOf(clip->id)->kind, clip->content.index()}];
    p.scroll(rest, scroll, p.u(kButton) * static_cast<float>(tools.size()), Axis::Across);
    float x = rest.x - scroll.at;
    for (const Tool* tool : tools) {
        const Rect place{x, rest.y, p.u(kButton), rest.h};
        x += place.w;
        if (!p.visible(place)) continue;
        const bool unlinked = tool->icon == Icon::Link && !session.project().linked;
        const bool locked = tool->icon == Icon::Lock && clip != nullptr;
        const bool silent = tool->icon == Icon::Volume && clip != nullptr && clip->sound.muted;
        drawTool(p, place, unlinked ? Icon::Unlink : silent ? Icon::Mute : tool->icon, tool->label, locked ? color::accent : color::text, [this, tool] { tool->run(desk_); });
    }
}

void ToolBar::drawTool(Painter& p, const Rect& place, Icon icon, std::string_view label, Color ink, Painter::Action action) {
    Rect inner = place.inset(p.u(1), p.u(6));
    p.icon(inner.cutTop(p.u(24)), icon, ink);
    p.label(inner, label, Font::Small, color::muted, Side::Center);
    p.answer(place.inset(p.u(1), p.u(3)), p.u(radius::small));
    p.onTap(place, std::move(action));
}

}  // namespace kortavo::ui
