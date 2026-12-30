#include "ui/home_screen.h"

#include <array>
#include <cmath>
#include <ctime>

#include "base/files.h"
#include "studio/cover.h"
#include "studio/portable.h"
#include "ui/formats.h"

namespace kortavo::ui {
namespace {

constexpr size_t kCoversAtOnce = 3;
constexpr float kCard = 200, kGap = 12, kName = 42, kBar = 56;
constexpr float kPicture = 0.72f;                 // the height of a cover, for its width
constexpr float kLatest = 0.5f, kLatestMost = 220;  // the same of the project worked on last, and its largest height
constexpr float kStarts = 136, kFormat = 62, kHeading = 38;

std::string dateOf(std::time_t time) {
    std::array<char, 32> text{};
    std::tm local{};
    localtime_r(&time, &local);
    std::strftime(text.data(), text.size(), "%d/%m/%Y", &local);
    return text.data();
}

}  // namespace

HomeScreen::HomeScreen(Host& host) : host_(host), settings_(host) {
    reload();
    makeMissingCovers();
}

// Of projects that came from elsewhere, or were left when there was no time for one. A few each time: a cover that cannot
// be made shall not hold up the others for ever.
void HomeScreen::makeMissingCovers() {
    size_t left = kCoversAtOnce;
    for (const storage::ProjectSummary& project : projects_) {
        if (project.duration == 0 || files::exists(project.cover)) continue;
        timeline::Project whole;
        if (host_.tools().store.load(project.id, whole).ok()) studio::makeCover(host_.tools(), host_.background(), project.id, whole);
        if (--left == 0) return;
    }
}

void HomeScreen::reload() {
    projects_ = host_.tools().store.list();
    covers_.clear();
}

void HomeScreen::update() {
    // The cover of the project that was just left comes a moment later.
    const bool busy = host_.background().busy();
    if (coversWereBusy_ && !busy) covers_.clear();
    coversWereBusy_ = busy;
}

void HomeScreen::run(const Status& status) {
    if (!status.ok()) host_.say(status.message());
    reload();
}

void HomeScreen::create() {
    const storage::Preferences& preferences = host_.tools().preferences.get();
    create(preferences.ratioWidth, preferences.ratioHeight);
}

void HomeScreen::create(int ratioWidth, int ratioHeight) {
    std::string id;
    timeline::Project project;
    project.name = "Project " + std::to_string(projects_.size() + 1);
    project.canvas.ratioWidth = ratioWidth;
    project.canvas.ratioHeight = ratioHeight;
    const Status status = host_.tools().store.create(project, id);
    if (status.ok()) host_.openProject(id);
    else host_.say(status.message());
}

void HomeScreen::pack(const storage::ProjectSummary& project) {
    studio::packProject(host_.tools(), host_.worker(), project.id, project.name, [&host = host_](const Status& status, const std::string& path) { offerPackage(host, status, path); });
}

void HomeScreen::unpack() {
    host_.tools().phone.pick(studio::PickKind::Projects, false, [this](std::vector<studio::PickedFile> files) {
        if (files.empty()) return;
        studio::openPackage(host_.tools(), host_.worker(), files.front(), [this](const Status& status, const std::string&) {
            run(status);
            if (status.ok()) host_.say("The project is here, with all its files");
        });
    });
}

void HomeScreen::showMenu(const storage::ProjectSummary& project) {
    host_.ask(Dialog::menu(project.name,
                           {{"Rename", Icon::Edit, [this, project] {
                                 host_.ask(Dialog::prompt("Rename project", project.name, "Rename", [this, id = project.id](const std::string& name) { run(host_.tools().store.rename(id, name)); }));
                             }},
                            {"Duplicate", Icon::Duplicate, [this, id = project.id] { run(host_.tools().store.duplicate(id)); }},
                            {"Take to another device", Icon::Export, [this, project] { pack(project); }},
                            {"Delete", Icon::Delete, [this, project] {
                                 host_.ask(Dialog::confirm("Delete \"" + project.name + "\"?", "The project and the files imported into it go for good. Your gallery keeps its own.", "Delete",
                                                           [this, id = project.id] { run(host_.tools().store.remove(id)); }));
                             }, true}}));
}

std::shared_ptr<const Pixels> HomeScreen::coverOf(const storage::ProjectSummary& project) {
    const auto [slot, isNew] = covers_.try_emplace(project.id);
    if (isNew) {
        const media::FramePtr frame = host_.tools().library.loadImage(project.cover);
        if (frame && frame->pixels() != nullptr) slot->second = std::shared_ptr<const Pixels>(frame, frame->pixels());
    }
    return slot->second;
}

void HomeScreen::draw(Painter& p, const Rect& safe) {
    Rect rest = safe.inset(p.u(size::gutter), 0);
    drawBar(p, rest.cutTop(p.u(kBar)));
    if (page_ == Page::Projects) drawProjects(p, rest);
    else settings_.draw(p, rest);
}

bool HomeScreen::onKey(Key key) {
    if (key != Key::Back || page_ == Page::Projects) return false;
    page_ = Page::Projects;
    return true;
}

void HomeScreen::drawBar(Painter& p, Rect rect) {
    if (page_ == Page::Settings) {
        p.iconButton(rect.cutLeft(p.u(36)), Icon::Back, [this] { page_ = Page::Projects; });
        p.label(rect, "Settings", Font::Title);
        return;
    }
    p.iconButton(rect.cutRight(p.u(40)), Icon::Settings, [this] { page_ = Page::Settings; });
    p.button(rect.cutRight(p.u(88)).inset(0, p.u(11)), "Open", [this] { unpack(); }, ButtonStyle::Plain, Icon::Import);
    p.label(rect, "Kortavo", Font::Title);
}

void HomeScreen::drawProjects(Painter& p, const Rect& rest) {
    const float gap = p.u(kGap);
    const auto columns = static_cast<size_t>(std::max(2, static_cast<int>(rest.w / p.u(kCard))));
    const float width = (rest.w - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns), height = width * kPicture + p.u(kName);
    const size_t others = projects_.empty() ? 0 : projects_.size() - 1;  // without the latest, which has a place of its own
    const auto rows = static_cast<float>((others + columns - 1) / columns);
    const float latest = std::min(rest.w * kLatest, p.u(kLatestMost)) + p.u(kName);
    const float top = p.u(kStarts) + (projects_.empty() ? 0 : p.u(kHeading) + latest) + (others == 0 ? 0 : p.u(kHeading));

    const Painter::Clipped clipped = p.clip(rest);
    p.scroll(rest, scroll_, top + rows * (height + gap) + gap, Axis::Down);
    Rect head{rest.x, rest.y - scroll_.at, rest.w, top};
    drawStarts(p, head.cutTop(p.u(kStarts)));
    if (projects_.empty()) return drawNothing(p, {rest.x, head.y, rest.w, rest.bottom() - head.y});
    p.label(head.cutTop(p.u(kHeading)), "Continue", Font::Small, color::muted);
    drawCard(p, head.cutTop(latest), projects_.front());
    if (others == 0) return;
    Rect heading = head.cutTop(p.u(kHeading));
    p.label(heading.cutRight(p.u(60)), std::to_string(others), Font::Small, color::faint, Side::Right);
    p.label(heading, "Other projects", Font::Small, color::muted);
    for (size_t i = 0; i < others; i++) {
        const auto column = static_cast<float>(i % columns), row = static_cast<float>(i / columns);
        const Rect card{rest.x + column * (width + gap), head.y + row * (height + gap), width, height};
        if (p.visible(card)) drawCard(p, card, projects_[i + 1]);
    }
}

void HomeScreen::drawNothing(Painter& p, const Rect& rest) const {
    const Rect box{rest.x, rest.y + rest.h * 0.25f, rest.w, p.u(110)};
    p.icon({box.x, box.y, box.w, p.u(50)}, Icon::Film, color::faint, 40);
    p.label({box.x, box.y + p.u(56), box.w, p.u(22)}, "Nothing here yet", Font::Body, color::muted, Side::Center);
    p.label({box.x, box.y + p.u(78), box.w, p.u(20)}, "Your projects save themselves and wait here", Font::Small, color::faint, Side::Center);
}

// One card for all that begins a project: the usual way, and each format below it.
void HomeScreen::drawStarts(Painter& p, Rect rect) {
    p.canvas.fill(rect, color::surface, p.u(radius::large));
    rect = rect.inset(p.u(10), p.u(10));
    p.button(rect.cutTop(p.u(44)), "New project", [this] { create(); }, ButtonStyle::Accent, Icon::Add);
    rect.cutTop(p.u(8));
    const Painter::Clipped clipped = p.clip(rect);
    const float width = std::max(p.u(kFormat), rect.w / static_cast<float>(kFormats.size()));
    p.scroll(rect, formats_, width * static_cast<float>(kFormats.size()), Axis::Across);
    Rect row{rect.x - formats_.at, rect.y, width * static_cast<float>(kFormats.size()), rect.h};
    for (const Format& format : kFormats) {
        const Rect place = row.cutLeft(width);
        if (!p.visible(place)) continue;
        Rect inner = place.inset(0, p.u(4));
        drawFormat(p, inner.cutTop(p.u(34)), format, p.u(26), color::accent);
        p.label(inner, format.ratio, Font::Small, color::muted, Side::Center);
        p.onTap(place, [this, &format] { create(format.width, format.height); });
    }
}

void HomeScreen::drawPicture(Painter& p, const Rect& rect, const storage::ProjectSummary& project) {
    p.canvas.fill(rect, color::surface, p.u(radius::large));
    if (const auto cover = coverOf(project)) p.canvas.picture(cover, rect, p.u(radius::large));
    else p.icon(rect, Icon::Film, color::faint, 30);
    const std::string length = clockText(project.duration);
    const float width = p.canvas.textWidth(Font::Small, length) + p.u(10);
    const Rect tag{rect.right() - width - p.u(7), rect.bottom() - p.u(24), width, p.u(17)};
    p.canvas.fill(tag, color::dim, p.u(5));
    p.label(tag, length, Font::Small, color::onPicture, Side::Center);
}

void HomeScreen::drawCard(Painter& p, const Rect& rect, const storage::ProjectSummary& project) {
    Rect below = rect;
    drawPicture(p, below.cutTop(rect.h - p.u(kName)), project);
    p.onTap(rect, [this, id = project.id] { host_.openProject(id); });
    p.iconButton(below.cutRight(p.u(30)), Icon::More, [this, project] { showMenu(project); }, color::muted);
    below.cutLeft(p.u(2));
    below.cutTop(p.u(5));
    p.label(below.cutTop(p.u(18)), project.name);
    p.label(below.cutTop(p.u(15)), dateOf(project.changed), Font::Small, color::faint);
}

}  // namespace kortavo::ui
