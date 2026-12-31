#include <algorithm>
#include <optional>

#include "edit/operations.h"
#include "studio/rhythm.h"
#include "studio/cover.h"
#include "studio/portable.h"
#include "studio/silence.h"
#include "ui/panels.h"
#include "ui/template_dialogs.h"

namespace kortavo::ui::panels {
namespace {

using studio::Session;
using timeline::Project;

constexpr Micros kFrame = kSecond / 30;

// What is needed now and then, each as one button. A new one is a line in `kUtilities`.
struct Utility {
    Icon icon;
    std::string_view label;
    void (*run)(Desk&);
    bool (*isOn)(Desk&) = nullptr;  // for what stays on until it is tapped again
    // While it is on, where that is not the same.
    std::optional<Icon> iconOn = std::nullopt;
    std::string_view labelOn = {};
};

void savePicture(Desk& desk) {
    Session& session = desk.session();
    studio::saveStill(desk.host().tools(), desk.host().worker(), session.project(), session.playhead(), [&session](const Status& status, const std::string& place) {
        if (status.ok()) session.say("Saved in " + place);
        else session.say(status);
    });
}

void rename(Desk& desk) {
    Session& session = desk.session();
    desk.host().ask(Dialog::prompt("Rename project", session.project().name, "Rename", [&session](const std::string& name) { session.change([&](Project& project) { project.name = name; }); }));
}

void duplicate(Desk& desk) {
    Session& session = desk.session();
    session.save();
    const Status status = desk.host().tools().store.duplicate(session.id());
    if (status.ok()) session.say("The copy is in the list of projects");
    else session.say(status);
}

// The project in one file, for another device.
void exportProject(Desk& desk) {
    Session& session = desk.session();
    session.pause();
    session.save();
    Host& host = desk.host();
    studio::packProject(host.tools(), host.worker(), session.id(), session.project().name, [&host](const Status& status, const std::string& path) { offerPackage(host, status, path); });
}

// To begin others with.
void saveTemplate(Desk& desk) {
    Session& session = desk.session();
    if (session.whole().duration() == 0) return session.say("Add a video or a photo first");
    session.pause();
    Host& host = desk.host();
    askForTemplate(host, session.whole().name, [&host, &session](const std::string& name) {
        session.save();
        keepTemplate(host, session.id(), name);
    });
}

bool anyVideo(const Project& project, bool (*is)(const Project&, const timeline::Clip&)) {
    const std::vector<timeline::Clip>& clips = project.main().clips;
    return std::any_of(clips.begin(), clips.end(), [&](const timeline::Clip& clip) { return is(project, clip); });
}

bool areVideosMuted(Desk& desk) {
    const Project& project = desk.session().project();
    return anyVideo(project, timeline::hasSound) && !anyVideo(project, timeline::makesSound);
}

void muteVideos(Desk& desk) {
    Session& session = desk.session();
    if (!anyVideo(session.project(), timeline::hasSound)) return session.say("No video in the main track has sound");
    const bool mute = !areVideosMuted(desk);
    session.change([mute](Project& project) {
        for (timeline::Clip& clip : project.main().clips) clip.sound.muted = mute;
    });
    session.say(mute ? "The videos are silent now" : "The videos can be heard again");
}

template <int direction>
void step(Desk& desk) {
    Session& session = desk.session();
    session.pause();
    session.seek(session.playhead() + direction * kFrame);
}

void clearMarkers(Desk& desk) {
    Session& session = desk.session();
    if (!studio::clearMarks(session)) session.say("Tap the head of the playhead to mark a moment");
}

void evenPictures(Desk& desk) {
    Session& session = desk.session();
    desk.host().ask(Dialog::prompt("Seconds for every photo", "3", "Set", [&session](const std::string& text) {
        const double seconds = std::strtod(text.c_str(), nullptr);
        if (seconds < 0.1 || seconds > 3600) return;
        int count = 0;
        session.change([&](Project& project) { count = edit::setPictureTimes(project, fromSeconds(seconds)); });
        session.say(count == 0 ? "There are no photos in the main track" : std::to_string(count) + " photos changed");
    }));
}

void showDetails(Desk& desk) {
    const Project& project = desk.session().project();
    size_t clips = 0;
    for (const timeline::Track& track : project.tracks) clips += track.clips.size();
    desk.host().ask(Dialog::confirm(project.name,
                                    "Length: " + preciseClockText(project.duration()) + "\nFormat: " + std::to_string(project.canvas.ratioWidth) + ":" + std::to_string(project.canvas.ratioHeight) +
                                        "\nTracks: " + std::to_string(project.tracks.size()) + "\nClips: " + std::to_string(clips) + "\nImported files: " + std::to_string(project.assets.size()),
                                    "Close", [] {}));
}

template <bool storage::Preferences::* member>
void toggle(Desk& desk) {
    desk.host().tools().preferences.change([](storage::Preferences& to) { to.*member = !(to.*member); });
}

template <bool storage::Preferences::* member>
bool isOn(Desk& desk) {
    return desk.host().tools().preferences.get().*member;
}

constexpr Utility kUtilities[] = {
    {Icon::Ratio, "Format", [](Desk& desk) { desk.open(canvas(desk)); }},
    {Icon::Settings, "Settings", [](Desk& desk) { desk.showSettings(); }},
    {Icon::Split, "Cut silences", [](Desk& desk) { studio::cutSilences(desk.session(), desk.host().worker()); }},
    {Icon::Snapshot, "Picture", savePicture},
    {Icon::Volume, "Mute videos", muteVideos, areVideosMuted, Icon::Mute, "Videos muted"},
    {Icon::Picture, "Photo times", evenPictures},
    {Icon::Crop, "Thirds", toggle<&storage::Preferences::thirds>, isOn<&storage::Preferences::thirds>},
    {Icon::Mask, "Safe areas", toggle<&storage::Preferences::safeAreas>, isOn<&storage::Preferences::safeAreas>},
    {Icon::Level, "Scopes", toggle<&storage::Preferences::scopes>, isOn<&storage::Preferences::scopes>},
    {Icon::Previous, "Frame back", step<-1>},
    {Icon::Next, "Frame on", step<1>},
    {Icon::Beat, "Clear marks", clearMarkers},
    {Icon::Caption, "Captions", [](Desk& desk) { desk.open(captions(desk)); }},
    {Icon::Edit, "Rename", rename},
    {Icon::Duplicate, "Copy", duplicate},
    {Icon::Package, "Export project", exportProject},
    {Icon::Replace, "Swap media", [](Desk& desk) { desk.open(swapMedia(desk)); }},
    {Icon::Bookmark, "Save template", saveTemplate},
    {Icon::Film, "Details", showDetails},
    {Icon::Speed, "Player stats", toggle<&storage::Preferences::health>, isOn<&storage::Preferences::health>},
    {Icon::Keyboard, "Shortcuts", [](Desk& desk) { desk.open(shortcuts(desk)); }},  // the last: only with a keyboard
};

class UtilityPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Utilities"; }
    float height() const override { return 350; }

    void draw(Painter& p, Rect rect) override {
        constexpr size_t kColumns = 4;
        const float gap = p.u(8), width = (rect.w - gap * (kColumns - 1)) / kColumns, height = p.u(58);
        const size_t count = std::size(kUtilities) - (p.view.hasMouse ? 0 : 1);
        const Painter::Clipped clipped = p.clip(rect);
        p.scroll(rect, scroll_, static_cast<float>((count + kColumns - 1) / kColumns) * (height + gap), Axis::Down);
        for (size_t i = 0; i < count; i++) {
            const Utility& utility = kUtilities[i];
            const Rect place{rect.x + static_cast<float>(i % kColumns) * (width + gap), rect.y + static_cast<float>(i / kColumns) * (height + gap) - scroll_.at, width, height};
            if (!p.visible(place)) continue;
            const bool on = utility.isOn != nullptr && utility.isOn(desk_);
            p.tile(place, on ? utility.iconOn.value_or(utility.icon) : utility.icon, on && !utility.labelOn.empty() ? utility.labelOn : utility.label, on, [this, &utility] { utility.run(desk_); });
        }
    }

private:
    Scroll scroll_;
};

}  // namespace

Dialog projectMenu(Desk& desk, Point at) {
    std::vector<Dialog::Choice> choices;
    for (const Utility& utility : kUtilities) {
        const bool on = utility.isOn != nullptr && utility.isOn(desk);
        choices.push_back({std::string(on && !utility.labelOn.empty() ? utility.labelOn : utility.label), on ? Icon::Check : utility.icon, [&desk, &utility] { utility.run(desk); }});
    }
    Dialog menu = Dialog::menu({}, std::move(choices));
    menu.at = at;
    return menu;
}

void goToTime(Desk& desk) {
    Session& session = desk.session();
    session.pause();
    desk.host().ask(Dialog::prompt("Go to second", std::to_string(session.playhead() / kSecond), "Go", [&session](const std::string& text) { session.seek(fromSeconds(std::strtod(text.c_str(), nullptr))); }));
}

PanelPtr utilities(Desk& desk) { return std::make_unique<UtilityPanel>(desk); }

}  // namespace kortavo::ui::panels
