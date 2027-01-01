#include "ui/home_screen.h"

#include <array>
#include <cmath>
#include <ctime>

#include "base/files.h"
#include "studio/new_project.h"
#include "studio/cover.h"
#include "studio/portable.h"
#include "studio/templates.h"
#include "ui/formats.h"
#include "ui/template_dialogs.h"

namespace kortavo::ui {
namespace {

constexpr size_t kCoversAtOnce = 3;
constexpr float kCard = 200, kGap = 12, kName = 42, kBar = 56, kTabs = 54;
constexpr float kPicture = 0.72f;                 // the height of a cover, for its width
constexpr float kLatest = 0.5f, kLatestMost = 220;  // the same of the project worked on last, and its largest height
constexpr float kLatestWidest = 480, kPage = 520;   // on a wide screen; the settings
constexpr float kHeading = 38;
constexpr float kDeskWidth = 860, kSide = 208;     // from here on the pages of a computer stand at the left, so wide
constexpr float kPlus = 60, kPlusAbove = 24;       // the round button, and how far it rises above the bar
constexpr float kFormat = 84, kFirst = 44;         // the height of a format to begin with, and of the way without one
constexpr size_t kInRow = 4;

std::string dateOf(std::time_t time) {
    std::array<char, 32> text{};
    std::tm local{};
    localtime_r(&time, &local);
    std::strftime(text.data(), text.size(), "%d/%m/%Y", &local);
    return text.data();
}

}  // namespace

HomeScreen::HomeScreen(Host& host) : host_(host), storage_(host), settings_(host, &storage_) {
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
    templates_ = host_.tools().templates.list();
    covers_.clear();
    storage_.measure();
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

void HomeScreen::create(int ratioWidth, int ratioHeight, bool asFirst) {
    host_.tools().preferences.change([&](storage::Preferences& to) {
        to.formatOfFirst = asFirst;
        to.ratioWidth = ratioWidth;
        to.ratioHeight = ratioHeight;
    });
    std::string id;
    timeline::Canvas canvas;
    canvas.ratioWidth = ratioWidth;
    canvas.ratioHeight = ratioHeight;
    canvas.asFirst = asFirst;
    const Status status = studio::newProject(host_.tools(), canvas, id);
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
                            {"Save template", Icon::Bookmark, [this, project] {
                                 if (project.duration == 0) return host_.say("There is nothing in this project yet");
                                 askForTemplate(host_, project.name, [this, id = project.id](const std::string& name) { keepTemplate(host_, id, name, [this] { reload(); }); });
                             }},
                            {"Export project", Icon::Package, [this, project] { pack(project); }},
                            {"Delete", Icon::Delete, [this, project] {
                                 host_.ask(Dialog::confirm("Delete \"" + project.name + "\"?", "The project and the files imported into it go for good. Your gallery keeps its own.", "Delete",
                                                           [this, id = project.id] { run(host_.tools().store.remove(id)); }));
                             }, true}}));
}

void HomeScreen::beginWith(const storage::ProjectSummary& project) {
    studio::beginWithTemplate(host_.tools(), host_.worker(), project.id, project.name, [&host = host_](const Status& status, const std::string& id) {
        if (status.ok()) host.openFromTemplate(id);
        else if (!status.wasCancelled()) host.say(status.message());
    });
}

void HomeScreen::showTemplateMenu(const storage::ProjectSummary& project) {
    host_.ask(Dialog::menu(project.name,
                           {{"Rename", Icon::Edit, [this, project] {
                                 host_.ask(Dialog::prompt("Rename template", project.name, "Rename", [this, id = project.id](const std::string& name) { run(host_.tools().templates.rename(id, name)); }));
                             }},
                            {"Delete", Icon::Delete, [this, project] {
                                 host_.ask(Dialog::confirm("Delete \"" + project.name + "\"?", "Projects made with this template stay.", "Delete", [this, id = project.id] { run(host_.tools().templates.remove(id)); }));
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

// The pages at the left, as the programs of a computer have them, and the projects beside them.
void HomeScreen::drawAtDesk(Painter& p, Rect rest) {
    drawSide(p, rest.cutLeft(p.u(kSide)));
    const Rect whole = rest;
    rest = rest.inset(p.u(28), 0);
    Rect bar = rest.cutTop(p.u(72));
    if (page_ == Page::Projects) p.button(bar.cutRight(p.u(160)).inset(0, p.u(18)), "Open a project", [this] { unpack(); }, ButtonStyle::Plain, Icon::Import);
    p.label(bar, page_ == Page::Projects ? "Projects" : page_ == Page::Templates ? "Templates" : "Settings", Font::Title);
    drawPage(p, rest);
    if (starting_) drawStarts(p, whole);
}

void HomeScreen::drawSide(Painter& p, Rect rect) {
    p.canvas.fill(rect, color::surface, 0);
    rect = rect.inset(p.u(14), 0);
    p.label(rect.cutTop(p.u(72)).inset(p.u(6), 0), "Kortavo", Font::Title);
    p.button(rect.cutTop(p.u(40)), "New project", [this] { starting_ = true; }, ButtonStyle::Accent, Icon::Add);
    rect.cutTop(p.u(16));
    const auto entry = [&](Page page, Icon icon, std::string_view name) {
        const Rect place = rect.cutTop(p.u(38));
        rect.cutTop(p.u(4));
        const bool on = page == page_;
        if (on) p.canvas.fill(place, color::raised, p.u(radius::medium));
        p.answer(place, p.u(radius::medium));
        Rect inner = place.inset(p.u(10), 0);
        p.icon(inner.cutLeft(p.u(size::icon)), icon, on ? color::accent : color::muted);
        inner.cutLeft(p.u(12));
        p.label(inner, name, Font::Body, on ? color::text : color::muted);
        p.onTap(place, [this, page] {
            page_ = page;
            starting_ = false;
        });
    };
    entry(Page::Projects, Icon::Film, "Projects");
    entry(Page::Templates, Icon::Bookmark, "Templates");
    entry(Page::Settings, Icon::Settings, "Settings");
}

// All of them alike, the newest first.
void HomeScreen::drawAllProjects(Painter& p, const Rect& rest) {
    if (projects_.empty()) return drawNothing(p, rest);
    const Grid grid = gridFor(p, rest);
    const Painter::Clipped clipped = p.clip(rest);
    p.scroll(rest, scroll_, grid.length(projects_.size()) + p.u(12), Axis::Down);
    for (size_t i = 0; i < projects_.size(); i++) {
        const Rect card = grid.place(rest, rest.y - scroll_.at, i);
        if (p.visible(card)) drawProject(p, card, projects_[i]);
    }
}

void HomeScreen::drawPage(Painter& p, const Rect& rest) {
    if (page_ == Page::Projects && atDesk_) drawAllProjects(p, rest);
    else if (page_ == Page::Projects) drawProjects(p, rest);
    else if (page_ == Page::Templates) drawTemplates(p, rest);
    else settings_.draw(p, rest.w <= p.u(kPage) ? rest : atDesk_ ? Rect{rest.x, rest.y, p.u(kPage), rest.h} : rest.inset((rest.w - p.u(kPage)) / 2, 0));
}

void HomeScreen::draw(Painter& p, const Rect& safe) {
    atDesk_ = p.view.hasMouse && safe.w >= p.u(kDeskWidth) && safe.w > safe.h;
    if (atDesk_) return drawAtDesk(p, safe);
    Rect rest = safe;
    const Rect tabs = rest.cutBottom(p.u(kTabs)), above = rest;
    rest = rest.inset(p.u(size::gutter), 0);
    drawBar(p, rest.cutTop(p.u(kBar)));
    drawPage(p, rest);
    if (starting_) drawStarts(p, above);
    drawTabs(p, tabs);  // last: its button lies over the list
}

bool HomeScreen::onKey(Key key) {
    if (key != Key::Back || (!starting_ && page_ == Page::Projects)) return false;
    if (starting_) starting_ = false;
    else page_ = Page::Projects;
    return true;
}

void HomeScreen::drawBar(Painter& p, Rect rect) {
    if (page_ == Page::Projects) p.iconButton(rect.cutRight(p.u(40)).movedBy(p.u(8), 0), Icon::Import, [this] { unpack(); }, color::muted);
    if (page_ == Page::Templates) p.iconButton(rect.cutLeft(p.u(40)).movedBy(-p.u(8), 0), Icon::Back, [this] { page_ = Page::Projects; });
    p.label(rect, page_ == Page::Projects ? "Kortavo" : page_ == Page::Templates ? "Templates" : "Settings", Font::Title);
}

void HomeScreen::drawTabs(Painter& p, Rect rect) {
    p.canvas.fill({rect.x, rect.y, rect.w, p.view.screen.bottom() - rect.y}, color::surface, 0);
    p.canvas.fill({rect.x, rect.y, rect.w, p.u(0.8f)}, color::line, 0);
    p.onTap(rect, {});
    const float width = rect.w / 3;
    const auto draw = [&](Page page, Icon icon, std::string_view label) {
        const Rect place = rect.cutLeft(width);
        Rect inner = place.inset(0, p.u(6));
        const Color ink = page == page_ || (page == Page::Projects && page_ == Page::Templates) ? color::accent : color::muted;
        p.icon(inner.cutTop(p.u(22)), icon, ink);
        p.label(inner, label, Font::Small, ink, Side::Center);
        p.onTap(place, [this, page] {
            page_ = page;
            starting_ = false;
        });
    };
    draw(Page::Projects, Icon::Film, "Projects");
    const Rect middle = rect.cutLeft(width);
    draw(Page::Settings, Icon::Settings, "Settings");
    drawPlus(p, middle);
}

// A round button that is larger than the bar.
void HomeScreen::drawPlus(Painter& p, const Rect& place) {
    const float side = p.u(kPlus);
    const Rect button{place.center().x - side / 2, place.y - p.u(kPlusAbove), side, side};
    p.canvas.fill(button.inset(-p.u(4), -p.u(4)), color::background, side);
    p.canvas.fill(button, starting_ ? color::raised : color::accent, side / 2);
    p.icon(button, starting_ ? Icon::Close : Icon::Add, starting_ ? color::text : color::onAccent, 30);
    for (const Rect& touch : {place, button}) p.onTap(touch, [this] { starting_ = !starting_; });
}

// What a new project begins with, over everything else until one is chosen.
void HomeScreen::drawStarts(Painter& p, const Rect& above) {
    const storage::Preferences& last = host_.tools().preferences.get();
    const Rect screen = p.view.screen;
    p.canvas.fill(screen, color::dim, 0);
    p.onTap(screen, [this] { starting_ = false; });
    p.onDrag(screen, {.begin = [](Point) {}, .move = [](Point, Point) {}, .end = [](Point) {}});  // what lies below stays still

    const float gap = p.u(8), pad = p.u(14);
    const auto rows = static_cast<float>((kFormats.size() + kInRow - 1) / kInRow);
    const float height = pad * 2 + p.u(kHeading) + 2 * p.u(kFirst) + gap + rows * (p.u(kFormat) + gap);
    const float width = std::min(above.w - p.u(size::gutter) * 2, p.u(440));
    const Rect card{above.center().x - width / 2, atDesk_ ? above.center().y - height / 2 : above.bottom() - p.u(kPlusAbove + 14) - height, width, height};
    p.canvas.fill(card, color::surface, p.u(radius::large));
    p.canvas.outline(card, color::line, p.u(radius::large), p.u(1));
    p.onTap(card, {});
    Rect rest = card.inset(pad, pad);
    p.label(rest.cutTop(p.u(kHeading)), "New project", Font::Title);

    const auto choice = [&](const Rect& place, bool on, int ratioWidth, int ratioHeight, bool asFirst) {
        p.canvas.fill(place, on ? color::accent : color::raised, p.u(radius::medium));
        p.onTap(place, [this, ratioWidth, ratioHeight, asFirst] { create(ratioWidth, ratioHeight, asFirst); });
        return on ? color::onAccent : color::text;
    };
    const Rect first = rest.cutTop(p.u(kFirst));
    p.label(first, "As the first video", Font::Body, choice(first, last.formatOfFirst, last.ratioWidth, last.ratioHeight, true), Side::Center);
    rest.cutTop(gap);
    const Rect ready = rest.cutTop(p.u(kFirst));
    p.canvas.fill(ready, color::raised, p.u(radius::medium));
    p.label(ready, "From a template", Font::Body, color::text, Side::Center);
    p.onTap(ready, [this] {
        page_ = Page::Templates;
        starting_ = false;
    });
    const float each = (rest.w - gap * static_cast<float>(kInRow - 1)) / static_cast<float>(kInRow);
    Rect row;
    for (size_t i = 0; i < kFormats.size(); i++) {
        const Format& format = kFormats[i];
        if (i % kInRow == 0) {
            rest.cutTop(gap);
            row = rest.cutTop(p.u(kFormat));
        }
        const Rect place = row.cutLeft(each);
        row.cutLeft(gap);
        const bool on = !last.formatOfFirst && last.ratioWidth == format.width && last.ratioHeight == format.height;
        const Color ink = choice(place, on, format.width, format.height, false);
        Rect inner = place.inset(p.u(3), p.u(7));
        drawFormat(p, inner.cutTop(p.u(34)), format, p.u(28), on ? ink : color::accent);
        p.label(inner.cutTop(inner.h * 0.55f), format.ratio, Font::Body, ink, Side::Center);
        p.label(inner, format.places, Font::Small, on ? ink : color::muted, Side::Center);
    }
}

void HomeScreen::drawProjects(Painter& p, const Rect& rest) {
    const Grid grid = gridFor(p, rest);
    const size_t others = projects_.empty() ? 0 : projects_.size() - 1;  // without the latest, which has a place of its own
    const float latest = std::min(rest.w * kLatest, p.u(kLatestMost)) + p.u(kName);
    const float top = (projects_.empty() ? 0 : p.u(kHeading) + latest) + (others == 0 ? 0 : p.u(kHeading));

    const Painter::Clipped clipped = p.clip(rest);
    p.scroll(rest, scroll_, top + grid.length(others) + p.u(kPlusAbove + 12), Axis::Down);
    Rect head{rest.x, rest.y - scroll_.at, rest.w, top};
    if (projects_.empty()) return drawNothing(p, {rest.x, head.y, rest.w, rest.bottom() - head.y});
    p.label(head.cutTop(p.u(kHeading)), "Continue", Font::Small, color::muted);
    Rect first = head.cutTop(latest);
    first.w = std::min(first.w, p.u(kLatestWidest));
    drawProject(p, first, projects_.front());
    if (others == 0) return;
    Rect heading = head.cutTop(p.u(kHeading));
    p.label(heading.cutRight(p.u(60)), std::to_string(others), Font::Small, color::faint, Side::Right);
    p.label(heading, "Other projects", Font::Small, color::muted);
    for (size_t i = 0; i < others; i++) {
        const Rect card = grid.place(rest, head.y, i);
        if (p.visible(card)) drawProject(p, card, projects_[i + 1]);
    }
}

HomeScreen::Grid HomeScreen::gridFor(const Painter& p, const Rect& rest) {
    const float gap = p.u(kGap);
    const auto columns = static_cast<size_t>(std::max(2, static_cast<int>(rest.w / p.u(kCard))));
    const float width = (rest.w - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    return {columns, width, width * kPicture + p.u(kName), gap};
}

Rect HomeScreen::Grid::place(const Rect& rest, float top, size_t i) const {
    return {rest.x + static_cast<float>(i % columns) * (width + gap), top + static_cast<float>(i / columns) * (height + gap), width, height};
}

void HomeScreen::drawTemplates(Painter& p, const Rect& rest) {
    if (templates_.empty()) {
        const Rect box{rest.x, rest.y + rest.h * 0.25f, rest.w, p.u(110)};
        p.icon({box.x, box.y, box.w, p.u(50)}, Icon::Bookmark, color::faint, 40);
        p.label({box.x, box.y + p.u(56), box.w, p.u(22)}, "No templates yet", Font::Body, color::muted, Side::Center);
        p.label({box.x, box.y + p.u(78), box.w, p.u(20)}, "\"Save template\" is in the menu of each project", Font::Small, color::faint, Side::Center);
        return;
    }
    const Grid grid = gridFor(p, rest);
    const Painter::Clipped clipped = p.clip(rest);
    p.scroll(rest, templateScroll_, grid.length(templates_.size()) + p.u(kPlusAbove + 12), Axis::Down);
    for (size_t i = 0; i < templates_.size(); i++) {
        const Rect card = grid.place(rest, rest.y - templateScroll_.at, i);
        if (p.visible(card)) drawCard(p, card, templates_[i], [this, project = templates_[i]] { beginWith(project); }, [this, project = templates_[i]] { showTemplateMenu(project); });
    }
}

void HomeScreen::drawNothing(Painter& p, const Rect& rest) {
    const Rect box{rest.x, rest.y + rest.h * 0.25f, rest.w, p.u(110)};
    p.icon({box.x, box.y, box.w, p.u(50)}, Icon::Film, color::faint, 40);
    p.label({box.x, box.y + p.u(56), box.w, p.u(22)}, "Nothing here yet", Font::Body, color::muted, Side::Center);
    p.label({box.x, box.y + p.u(78), box.w, p.u(20)}, p.view.hasMouse ? "Begin a new project, or drop a video here" : "Tap + to begin a movie", Font::Small, color::faint, Side::Center);
    if (!atDesk_) p.button(Rect{box.x, box.bottom() + p.u(14), box.w, p.u(size::button)}.inset((box.w - p.u(180)) / 2, 0), "Open a project", [this] { unpack(); }, ButtonStyle::Plain, Icon::Import);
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

void HomeScreen::drawProject(Painter& p, const Rect& rect, const storage::ProjectSummary& project) {
    drawCard(p, rect, project, [this, id = project.id] { host_.openProject(id); }, [this, project] { showMenu(project); });
}

void HomeScreen::drawCard(Painter& p, const Rect& rect, const storage::ProjectSummary& project, Painter::Action open, Painter::Action menu) {
    Rect below = rect;
    drawPicture(p, below.cutTop(rect.h - p.u(kName)), project);
    p.onTap(rect, std::move(open));
    p.iconButton(below.cutRight(p.u(30)), Icon::More, std::move(menu), color::muted);
    below.cutLeft(p.u(2));
    below.cutTop(p.u(5));
    p.label(below.cutTop(p.u(18)), project.name);
    const std::string size = storage_.sizeOf(project.id);
    const std::string about = project.problem.empty() ? dateOf(project.changed) + (size.empty() ? "" : "  \u00B7  " + size) : "Cannot be opened";
    p.label(below.cutTop(p.u(15)), about, Font::Small, color::faint);
}

}  // namespace kortavo::ui
