#include <array>
#include <optional>
#include <random>

#include "edit/operations.h"
#include "render/catalog.h"
#include "ui/panels.h"
#include "ui/tool_bar.h"

namespace kortavo::ui::panels {
namespace {

using timeline::BackdropContent;
using timeline::Clip;
using timeline::ClipId;

constexpr Micros kNewClip = 5 * kSecond;

enum class Where { Main, Over };

// At the playhead, and it moves at once: that is what it was made for.
void addBackdrop(Desk& desk, BackdropContent content, Where where) {
    studio::Session& session = desk.session();
    ClipId added = ClipId::None;
    session.pause();
    session.change([&](timeline::Project& project) {
        added = where == Where::Main ? edit::insertContentIntoMain(project, std::move(content), session.playhead(), kNewClip) : edit::addClip(project, std::move(content), session.playhead(), kNewClip);
    });
    const Clip* clip = session.project().clip(added);
    if (clip == nullptr) return;
    session.seek(clip->start);
    session.select(added);
    desk.closePanel();  // closed first: to go back and tap another would add a second one
    desk.open(backdrop(desk));
    session.play();
}

BackdropContent anyBackdrop() { return render::surprise(std::random_device{}()); }

const render::BackdropPreset* presetOf(std::string_view id) {
    for (const render::BackdropPreset& preset : render::backdropPresets()) {
        if (preset.id == id) return &preset;
    }
    return nullptr;
}

std::vector<Tile> patternsOf(int group) {  // below 0: all
    std::vector<Tile> tiles;
    for (const render::PatternEntry& entry : render::patterns()) {
        if (group < 0 || static_cast<int>(entry.group) == group) tiles.push_back({entry.id, entry.label});
    }
    return tiles;
}

// ---------------------------------------------------------------- those the user keeps, for every project

storage::BackdropStyles& kept(Host& host) { return host.tools().backdropStyles; }

// So that their pictures can be made.
void showKept(Host& host) {
    engine::Samples::Backdrops backdrops;
    for (const storage::BackdropStyle& style : kept(host).all()) backdrops[std::to_string(style.id)] = style.content;
    host.samples().setOwnBackdrops(std::move(backdrops));
}

void tell(Host& host, const Status& status, std::string done) {
    showKept(host);
    host.say(status.ok() ? std::move(done) : status.message());
}

void keep(Host& host, const BackdropContent& content) {
    const render::PatternEntry* pattern = render::findPattern(content.pattern);
    host.ask(Dialog::prompt("Save this background", kept(host).freeName(pattern == nullptr ? "Background" : std::string(pattern->label)), "Save", [&host, content](const std::string& name) {
        tell(host, kept(host).add(name, content), "Saved for all your projects");
    }));
}

// `now` is the background that is being edited, if any.
void showMenu(Host& host, int id, const BackdropContent* now) {
    const storage::BackdropStyle* style = kept(host).find(id);
    if (style == nullptr) return;
    std::vector<Dialog::Choice> choices;
    if (now != nullptr) choices.push_back({"Update to current", Icon::Replace, [&host, id, content = *now] { tell(host, kept(host).replace(id, content), "Updated"); }});
    choices.push_back({"Rename", Icon::Edit, [&host, id, name = style->name] {
        host.ask(Dialog::prompt("Rename background", name, "Rename", [&host, id](const std::string& to) { tell(host, kept(host).rename(id, to), "Renamed"); }));
    }});
    choices.push_back({"Delete", Icon::Delete, [&host, id, name = style->name] {
        host.ask(Dialog::confirm("Delete \"" + name + "\"?", "Movies that use it stay as they are.", "Delete", [&host, id] { tell(host, kept(host).remove(id), "Deleted"); }));
    }, true});
    host.ask(Dialog::menu(style->name, std::move(choices)));
}

void drawKept(Painter& p, const Rect& rect, Host& host, Scroll& scroll, const BackdropContent* now, const std::function<void(const BackdropContent&)>& pick) {
    std::vector<std::string> ids;
    std::vector<Tile> tiles;
    for (const storage::BackdropStyle& style : kept(host).all()) ids.push_back(std::to_string(style.id));
    for (size_t i = 0; i < ids.size(); i++) tiles.push_back({ids[i], kept(host).all()[i].name});
    if (tiles.empty()) {
        p.paragraph(rect.inset(p.u(12), p.u(16)), now == nullptr ? "Nothing saved yet. Open a background, change it as you like and save it: it will be here in every project." : "Nothing saved yet. What you save is here in every project.",
                    Font::Small, color::muted);
        return;
    }
    drawTiles(p, rect, host.samples(), engine::SampleKind::OwnBackdrop, tiles, "-", false, scroll, [&host, pick](const std::string& id) {
        if (const storage::BackdropStyle* style = kept(host).find(std::stoi(id))) pick(BackdropContent(style->content));
    }, false, [&host, content = now == nullptr ? std::optional<BackdropContent>() : *now](const std::string& id) { showMenu(host, std::stoi(id), content ? &*content : nullptr); });
}

// ---------------------------------------------------------------- choosing one

class GalleryPanel final : public Panel {
public:
    GalleryPanel(Desk& desk, Where where) : Panel(desk), where_(where) { showKept(host()); }

    std::string_view title() const override { return "Backgrounds"; }
    float height() const override { return 330; }

    void draw(Painter& p, Rect rect) override {
        Rect bar = rect.cutTop(p.u(34));
        p.button(bar.cutRight(p.u(108)), "Surprise", [this] { addBackdrop(desk_, anyBackdrop(), where_); }, ButtonStyle::Accent, Icon::Dice);
        bar.cutRight(p.u(8));
        std::vector<std::string_view> names{"Ready", "Saved"};
        for (const std::string_view name : render::patternGroups()) names.push_back(name);
        p.chips(bar, names, group_, groups_, [this](int i) {
            group_ = i;
            tiles_ = {};
        });
        rect.cutTop(p.u(8));
        if (group_ == 0) {
            ready_.draw(p, rect, tilesOf(render::backdropPresets()), "-", false, true, tiles_, [this](const std::string& id) {
                if (const auto* preset = presetOf(id)) addBackdrop(desk_, render::makeBackdrop(*preset), where_);
            });
        } else if (group_ == 1) {
            drawKept(p, rect, host(), tiles_, nullptr, [this](const BackdropContent& content) { addBackdrop(desk_, content, where_); });
        } else {
            patterns_.draw(p, rect, patternsOf(group_ - 2), "-", false, false, tiles_,
                      [this](const std::string& id) { addBackdrop(desk_, render::makeBackdrop(id), where_); });
        }
    }

private:
    Where where_;
    int group_ = 0;
    Front ready_{host(), engine::SampleKind::Backdrop}, patterns_{host(), engine::SampleKind::Pattern};
    Scroll groups_, tiles_;
};

// ---------------------------------------------------------------- from the phone, or made here

class SourcePanel final : public Panel {
public:
    SourcePanel(Desk& desk, Where where) : Panel(desk), where_(where) {}

    std::string_view title() const override { return where_ == Where::Main ? "Add to the movie" : "Add over the movie"; }
    float height() const override { return 190; }

    void draw(Painter& p, Rect rect) override {
        drawEntry(p, rect.cutTop(p.u(kEntry)), Icon::Import, "Import", "Videos and photos from this phone", [this] {
            desk_.closePanel();
            if (where_ == Where::Main) importMedia(desk_);
            else importOverlay(desk_);
        }, true);
        rect.cutTop(p.u(8));
        drawEntry(p, rect.cutTop(p.u(kEntry)), Icon::Background, "Create", kinds_, [this] { desk_.open(std::make_unique<GalleryPanel>(desk_, where_)); }, true);
    }

private:
    static constexpr float kEntry = 60;

    const std::string kinds_ = "Moving backgrounds  \u00B7  " + std::to_string(render::backdropPresets().size()) + " ready, " + std::to_string(render::patterns().size()) + " patterns";
    Where where_;
};

// ---------------------------------------------------------------- everything about one

class BackdropPanel final : public ClipPanel {
public:
    explicit BackdropPanel(Desk& desk) : ClipPanel(desk) { showKept(host()); }

    std::string_view title() const override { return "Background"; }
    float height() const override { return 330; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<BackdropContent>() != nullptr; }

    // Only this clip plays, over and over: at its end there would be nothing to see of what the sliders do.
    void update() override {
        const bool plays = session().playing();
        if (!clip().covers(session().playhead())) {
            session().seek(clip().start);
            if (plays || played_) session().play();
        }
        played_ = session().playing();
    }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 6> kTabs{"Settings", "Distortion", "Colors", "Pattern", "Ready", "Saved"};
        Rect bar = rect.cutTop(p.u(34));
        p.iconButton(bar.cutRight(p.u(38)), Icon::Dice, [this] { replace(anyBackdrop()); }, color::accent);
        p.iconButton(bar.cutRight(p.u(38)), Icon::Save, [this] { keep(host(), content()); }, color::accent);
        bar.cutRight(p.u(4));
        p.chips(bar, kTabs, tab_, tabs_, [this](int i) {
            tab_ = i;
            rows_ = {};
            tiles_ = {};
        });
        rect.cutTop(p.u(6));
        switch (tab_) {
            case 0: drawSettings(p, rect); break;
            case 1: drawDistortion(p, rect); break;
            case 2: drawPalettes(p, rect); break;
            case 3: drawPatterns(p, rect); break;
            case 4:
                ready_.draw(p, rect, tilesOf(render::backdropPresets()), "-", false, true, tiles_, [this](const std::string& id) {
                    if (const auto* preset = presetOf(id)) replace(render::makeBackdrop(*preset));
                });
                break;
            default:
                p.button(rect.cutTop(p.u(38)), "Save this one", [this] { keep(host(), content()); }, ButtonStyle::Plain, Icon::Save);
                rect.cutTop(p.u(8));
                drawKept(p, rect, host(), tiles_, &content(), [this](const BackdropContent& with) { replace(with); });
        }
    }

private:
    const BackdropContent& content() const { return *clip().as<BackdropContent>(); }
    void change(const std::function<void(BackdropContent&)>& to) const {
        apply([&](Clip& c) { to(*c.as<BackdropContent>()); });
    }
    void replace(BackdropContent with) const {
        change([&](BackdropContent& b) { b = std::move(with); });
    }

    void drawSettings(Painter& p, const Rect& rect) {
        Column rows(p, rect, rows_, length_);
        for (const std::string_view id : {"pattern-dial-1", "pattern-dial-2", "pattern-dial-3", "pattern-line", "pattern-glow"}) animate(p, rows, id);
        Rect movement = rows.row();
        movement.cutRight(p.u(30));  // where the others have their keyframe
        tune(p, movement, "Movement", content().speed, {0, timeline::kFastestBackdrop, 1}, percent(content().speed), [](Clip& c, Micros, float to) { c.as<BackdropContent>()->speed = to; });
        for (const std::string_view id : {"pattern-zoom", "pattern-turn"}) animate(p, rows, id);
    }

    void drawDistortion(Painter& p, Rect rect) {
        if (!content().warp.empty()) {
            Rect sliders = rect.cutTop(p.u(2 * Column::kRow));
            animate(p, sliders.cutTop(p.u(Column::kRow)), timeline::property("pattern-bend"));
            animate(p, sliders, timeline::property("pattern-bend-size"));
            rect.cutTop(p.u(6));
        }
        warps_.draw(p, rect, tilesOf(render::warps()), content().warp, true, true, tiles_, [this](const std::string& id) {
            change([&](BackdropContent& b) { b.warp = id; });
        });
    }

    void drawPalettes(Painter& p, const Rect& rect) {
        Column rows(p, rect, rows_, length_);
        drawReady(p, rows.row(62));
        const auto choose = [&](std::string_view name, Color BackdropContent::* which, Scroll& scroll) {
            Rect row = rows.row(44);
            p.label(row.cutLeft(p.u(58)), name, Font::Small, color::muted);
            drawColors(p, desk_, row, content().*which, scroll, [this, which](Color to) { change([&](BackdropContent& b) { b.*which = to; }); });
        };
        choose("Ground", &BackdropContent::first, first_);
        choose("Drawing", &BackdropContent::second, second_);
        choose("Accent", &BackdropContent::third, third_);
        p.button(rows.row(44).inset(0, p.u(4)), "Swap the colors", [this] {
            change([](BackdropContent& b) {
                const Color ground = b.first;
                b.first = b.second;
                b.second = b.third;
                b.third = ground;
            });
        }, ButtonStyle::Plain, Icon::Replace);
    }

    // Each palette as its ground with the two other colors on it.
    void drawReady(Painter& p, const Rect& rect) {
        const float width = p.u(58), step = width + p.u(8);
        const Painter::Clipped clipped = p.clip(rect);
        p.scroll(rect, palettes_, step * static_cast<float>(render::palettes().size()), Axis::Across);
        float x = rect.x - palettes_.at;
        for (const render::PaletteEntry& palette : render::palettes()) {
            Rect place{x, rect.y, width, rect.h};
            x += step;
            if (!p.visible(place)) continue;
            p.onTap(place, [this, &palette] { change([&](BackdropContent& b) { render::setPalette(b, palette); }); });
            const bool on = content().first == palette.first && content().second == palette.second && content().third == palette.third;
            p.label(place.cutBottom(p.u(20)), palette.label, Font::Small, on ? color::text : color::muted, Side::Center);
            place = place.inset(p.u(2), p.u(3));
            p.canvas.fill(place, palette.first, p.u(radius::medium));
            const Rect dots = place.inset(p.u(9), 0);
            const float dot = p.u(14);
            p.canvas.fill({dots.x, dots.center().y - dot / 2, dot, dot}, palette.second, dot / 2);
            p.canvas.fill({dots.right() - dot, dots.center().y - dot / 2, dot, dot}, palette.third, dot / 2);
            p.canvas.outline(place, on ? color::accent : color::line, p.u(radius::medium), p.u(on ? 2 : 1));
        }
    }

    void drawPatterns(Painter& p, Rect rect) {
        std::vector<std::string_view> names{"All"};
        for (const std::string_view name : render::patternGroups()) names.push_back(name);
        p.chips(rect.cutTop(p.u(32)), names, group_, groups_, [this](int i) {
            group_ = i;
            tiles_ = {};
        });
        rect.cutTop(p.u(6));
        patterns_.draw(p, rect, patternsOf(group_ - 1), content().pattern, false, group_ == 0, tiles_, [this](const std::string& id) {
            change([&](BackdropContent& b) { render::setPattern(b, id); });
        });
    }

    bool played_ = false;
    int tab_ = 0, group_ = 0;
    Front ready_{host(), engine::SampleKind::Backdrop}, patterns_{host(), engine::SampleKind::Pattern}, warps_{host(), engine::SampleKind::Warp};
    Scroll tabs_, rows_, tiles_, groups_, palettes_, first_, second_, third_;
    float length_ = 0;
};

}  // namespace

PanelPtr addMedia(Desk& desk) { return std::make_unique<SourcePanel>(desk, Where::Main); }
PanelPtr addOverlay(Desk& desk) { return std::make_unique<SourcePanel>(desk, Where::Over); }
PanelPtr backdrops(Desk& desk) { return std::make_unique<GalleryPanel>(desk, Where::Main); }
PanelPtr backdrop(Desk& desk) { return std::make_unique<BackdropPanel>(desk); }

}  // namespace kortavo::ui::panels
