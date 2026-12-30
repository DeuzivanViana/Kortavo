#include "ui/settings_view.h"

#include <array>

#include "base/version.h"
#include "ui/export_choices.h"
#include "ui/formats.h"

namespace kortavo::ui {

using storage::Preferences;

namespace {

constexpr float kThemeHeight = 104, kEnd = 36;  // the round button of the first page stands before the end

}  // namespace

void SettingsView::draw(Painter& p, const Rect& rect) {
    static constexpr std::array<std::string_view, 4> kTabs{"Themes", "Editing", "Export", "This phone"};  // as Tab
    Rect rest = rect;
    p.chips(rest.cutTop(p.u(36)), kTabs, static_cast<int>(tab_), tabs_, [this](int i) {
        tab_ = static_cast<Tab>(i);
        scroll_ = {};
    });
    rest.cutTop(p.u(8));
    switch (tab_) {
        case Tab::Themes: return drawThemes(p, rest);
        case Tab::Editing: return drawEditing(p, rest);
        case Tab::Export: return drawExport(p, rest);
        case Tab::Phone: return drawPhone(p, rest);
    }
}

void SettingsView::choice(Painter& p, Column& rows, std::string_view name, std::span<const std::string_view> labels, int current, Scroll& scroll, const std::function<void(Preferences&, int)>& set) {
    p.label(rows.row(30), name);
    p.chips(rows.row(36).inset(0, p.u(1)), labels, current, scroll, [this, set](int i) { host_.tools().preferences.change([&](Preferences& to) { set(to, i); }); });
    rows.row(6);
}

// Each as a small editor in its own colors.
void SettingsView::drawThemes(Painter& p, const Rect& rect) {
    storage::PreferencesFile& file = host_.tools().preferences;
    const bool dark = host_.tools().phone.prefersDark();
    Column rows(p, rect, scroll_, length_);
    const float gap = p.u(10), width = (rect.w - gap) / 2;
    Rect row;
    const auto card = [&](size_t place, std::string_view id, std::string_view label, const Palette& look) {
        if (place % 2 == 0) row = rows.row(kThemeHeight + 10);
        Rect box{rect.x + static_cast<float>(place % 2) * (width + gap), row.y, width, p.u(kThemeHeight)};
        if (!p.visible(box)) return;
        const bool on = file.get().theme == id;
        p.canvas.fill(box, look.background, p.u(radius::large));
        p.canvas.outline(box, on ? color::accent : color::line, p.u(radius::large), p.u(on ? 2.5f : 1));
        p.onTap(box, [&file, id = std::string(id)] { file.change([&](Preferences& to) { to.theme = id; }); });
        box = box.inset(p.u(12), p.u(10));
        Rect line = box.cutTop(p.u(20));
        p.label(line, label, Font::Body, look.text);
        p.canvas.fill(line.cutRight(p.u(26)).inset(0, p.u(4)), look.accent, p.u(6));
        box.cutTop(p.u(6));
        p.canvas.fill(box, look.surface, p.u(radius::small));
        Rect tracks = box.inset(p.u(6), p.u(6));
        const float height = (tracks.h - p.u(8)) / 3;
        constexpr std::array kKinds{timeline::TrackKind::Main, timeline::TrackKind::Text, timeline::TrackKind::Audio};
        for (size_t i = 0; i < kKinds.size(); i++) {
            const Rect lane = tracks.cutTop(height);
            tracks.cutTop(p.u(4));
            p.canvas.fill(lane, look.raised, p.u(3));
            p.canvas.fill({lane.x + lane.w * 0.14f * static_cast<float>(i), lane.y, lane.w * (0.9f - 0.2f * static_cast<float>(i)), lane.h}, colorOf(kKinds[i]), p.u(3));
        }
        p.canvas.fill({box.center().x, box.y + p.u(3), p.u(1.6f), box.h - p.u(6)}, look.bright, 0);
    };
    card(0, "", "As the phone", dark ? kDark : kLight);
    for (size_t i = 0; i < kThemes.size(); i++) card(i + 1, kThemes[i].id, kThemes[i].label, kThemes[i].palette);
    rows.row(kEnd);
}

void SettingsView::drawEditing(Painter& p, const Rect& rect) {
    storage::PreferencesFile& file = host_.tools().preferences;
    const Preferences& now = file.get();
    Column rows(p, rect, scroll_, length_);
    const auto toggle = [&](std::string_view name, bool Preferences::* member) {
        p.toggle(rows.row(44), name, now.*member, [&file, member] { file.change([member](Preferences& to) { to.*member = !(to.*member); }); });
    };
    toggle("Clips snap to each other", &Preferences::snapping);
    toggle("Vibrate when something snaps", &Preferences::vibration);
    toggle("Lines of thirds over the preview", &Preferences::thirds);
    toggle("Where TikTok and Reels put their buttons", &Preferences::safeAreas);
    static constexpr std::array<std::string_view, 3> kPreviews{"Automatic", "Original", "Fast"};  // as Preferences::Preview
    choice(p, rows, "Quality of the preview", kPreviews, static_cast<int>(now.preview), previews_, [](Preferences& to, int i) { to.preview = static_cast<Preferences::Preview>(i); });
    p.paragraph(rows.row(44), "Automatic and Fast show small copies of large videos. The exported movie is always made from the originals.", Font::Small, color::faint);

    p.label(rows.row(40).movedBy(0, p.u(4)), "New projects", Font::Small, color::muted);
    toggle("Format of the first video", &Preferences::formatOfFirst);
    std::array<std::string_view, kFormats.size()> ratios;
    int current = -1;
    for (size_t i = 0; i < kFormats.size(); i++) {
        ratios[i] = kFormats[i].ratio;
        if (kFormats[i].width == now.ratioWidth && kFormats[i].height == now.ratioHeight) current = static_cast<int>(i);
    }
    if (!now.formatOfFirst) choice(p, rows, "Format", ratios, current, formats_, [](Preferences& to, int i) {
        to.ratioWidth = kFormats[static_cast<size_t>(i)].width;
        to.ratioHeight = kFormats[static_cast<size_t>(i)].height;
    });
    rows.row(kEnd);
}

void SettingsView::drawExport(Painter& p, const Rect& rect) {
    const Preferences& now = host_.tools().preferences.get();
    Column rows(p, rect, scroll_, length_);
    choice(p, rows, "Resolution", kSideNames, placeOf(kSides, now.shortSide), sizes_, [](Preferences& to, int i) { to.shortSide = kSides[static_cast<size_t>(i)]; });
    choice(p, rows, "Frames per second", kRateNames, placeOf(kRates, now.framesPerSecond), rates_, [](Preferences& to, int i) { to.framesPerSecond = kRates[static_cast<size_t>(i)]; });
    choice(p, rows, "Format", kCodecNames, now.codec, codecs_, [](Preferences& to, int i) { to.codec = i; });
    rows.row(kEnd);
}

void SettingsView::drawPhone(Painter& p, const Rect& rect) {
    Column rows(p, rect, scroll_, length_);
    storage::PreferencesFile& file = host_.tools().preferences;
    p.toggle(rows.row(44), "Limit the app to 60 FPS", file.get().sixtyFrames, [&file] { file.change([](Preferences& to) { to.sixtyFrames = !to.sixtyFrames; }); });
    p.paragraph(rows.row(52), "Saves battery on screens of 90 or 120 Hz. Only for the app itself: movies are exported with as many frames as you choose.", Font::Small, color::faint);
    const auto fact = [&](std::string_view name, const std::string& value) {
        Rect row = rows.row(34);
        p.label(row.cutLeft(p.u(110)), name, Font::Small, color::muted);
        p.label(row, value.empty() ? "Unknown" : value, Font::Small, color::text, Side::Right);
    };
    fact("Graphics chip", host_.tools().graphics.name());
    fact("H.264 encoder", host_.tools().writers.encoderName(media::VideoCodec::H264));
    fact("H.265 encoder", host_.tools().writers.encoderName(media::VideoCodec::Hevc));
    fact("Kortavo", kVersion);
    rows.row(kEnd);
}

}  // namespace kortavo::ui
