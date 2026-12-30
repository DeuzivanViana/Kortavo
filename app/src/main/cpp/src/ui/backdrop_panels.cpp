#include <array>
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
constexpr const char* kShown = "drifting-grid";  // on the button that leads to all of them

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

// ---------------------------------------------------------------- choosing one

class GalleryPanel final : public Panel {
public:
    GalleryPanel(Desk& desk, Where where) : Panel(desk), where_(where) {}

    std::string_view title() const override { return "Backgrounds"; }
    float height() const override { return 330; }

    void draw(Painter& p, Rect rect) override {
        Rect bar = rect.cutTop(p.u(34));
        p.button(bar.cutRight(p.u(108)), "Surprise", [this] { addBackdrop(desk_, anyBackdrop(), where_); }, ButtonStyle::Accent, Icon::Dice);
        bar.cutRight(p.u(8));
        std::vector<std::string_view> names{"Ready"};
        for (const std::string_view name : render::patternGroups()) names.push_back(name);
        p.chips(bar, names, group_, groups_, [this](int i) {
            group_ = i;
            tiles_ = {};
        });
        rect.cutTop(p.u(8));
        if (group_ == 0) {
            drawTiles(p, rect, host().samples(), engine::SampleKind::Backdrop, tilesOf(render::backdropPresets()), "-", false, tiles_, [this](const std::string& id) {
                if (const auto* preset = presetOf(id)) addBackdrop(desk_, render::makeBackdrop(*preset), where_);
            });
        } else {
            drawTiles(p, rect, host().samples(), engine::SampleKind::Pattern, patternsOf(group_ - 1), "-", false, tiles_,
                      [this](const std::string& id) { addBackdrop(desk_, render::makeBackdrop(id), where_); });
        }
    }

private:
    Where where_;
    int group_ = 0;
    Scroll groups_, tiles_;
};

// ---------------------------------------------------------------- from the phone, or made here

class SourcePanel final : public Panel {
public:
    SourcePanel(Desk& desk, Where where) : Panel(desk), where_(where) {}

    std::string_view title() const override { return where_ == Where::Main ? "Add to the movie" : "Add over the movie"; }
    float height() const override { return 236; }

    void draw(Painter& p, Rect rect) override {
        rect = rect.inset(0, p.u(4));
        const float gap = p.u(10);
        const Rect left = rect.cutLeft((rect.w - gap) / 2);
        rect.cutLeft(gap);
        drawChoice(p, left, Icon::Import, "Import", "Videos and photos", nullptr, [this] {
            desk_.closePanel();
            if (where_ == Where::Main) importMedia(desk_);
            else importOverlay(desk_);
        });
        const auto film = host().samples().film(engine::SampleKind::Backdrop, kShown);
        if (film && film->size() > 1) p.lookAgainIn(kPictureTime);
        drawChoice(p, rect, Icon::Create, "Create", "Moving backgrounds", film ? (*film)[film->size() > 1 ? static_cast<size_t>(swingAt(p.seconds)) : 0] : nullptr,
                   [this] { desk_.open(std::make_unique<GalleryPanel>(desk_, where_)); });
    }

private:
    // What it leads to fills the upper part, or its sign does.
    static void drawChoice(Painter& p, const Rect& rect, Icon icon, std::string_view name, std::string_view about, const std::shared_ptr<const Pixels>& picture, Painter::Action action) {
        p.canvas.fill(rect, color::raised, p.u(radius::large));
        p.canvas.outline(rect, color::line, p.u(radius::large), p.u(1));
        Rect inner = rect.inset(p.u(8), p.u(8));
        Rect words = inner.cutBottom(p.u(46));
        words.cutTop(p.u(6));
        const Rect stage = inner;
        p.canvas.fill(stage, color::surface, p.u(radius::medium));
        if (picture) p.canvas.picture(picture, stage, p.u(radius::medium));
        const Rect sign = stage.centered(p.u(48));
        p.canvas.fill(sign, color::accent, sign.w / 2);
        p.icon(sign, icon, color::onAccent, 26);
        p.label(words.cutTop(words.h * 0.55f), name, Font::Body, color::text, Side::Center);
        p.label(words, about, Font::Small, color::muted, Side::Center);
        p.onTap(rect, std::move(action));
    }

    Where where_;
};

// ---------------------------------------------------------------- everything about one

class BackdropPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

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
        static constexpr std::array<std::string_view, 5> kTabs{"Settings", "Distortion", "Colors", "Pattern", "Ready"};
        Rect bar = rect.cutTop(p.u(34));
        p.iconButton(bar.cutRight(p.u(38)), Icon::Dice, [this] { replace(anyBackdrop()); }, color::accent);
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
            default:
                drawTiles(p, rect, host().samples(), engine::SampleKind::Backdrop, tilesOf(render::backdropPresets()), "-", false, tiles_, [this](const std::string& id) {
                    if (const auto* preset = presetOf(id)) replace(render::makeBackdrop(*preset));
                });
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
        drawTiles(p, rect, host().samples(), engine::SampleKind::Warp, tilesOf(render::warps()), content().warp, true, tiles_, [this](const std::string& id) {
            change([&](BackdropContent& b) { b.warp = id; });
        });
    }

    void drawPalettes(Painter& p, const Rect& rect) {
        Column rows(p, rect, rows_, length_);
        drawReady(p, rows.row(62));
        const auto choose = [&](std::string_view name, Color BackdropContent::* which, Scroll& scroll) {
            Rect row = rows.row(44);
            p.label(row.cutLeft(p.u(58)), name, Font::Small, color::muted);
            drawColors(p, row, content().*which, scroll, [this, which](Color to) { change([&](BackdropContent& b) { b.*which = to; }); });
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
        drawTiles(p, rect, host().samples(), engine::SampleKind::Pattern, patternsOf(group_ - 1), content().pattern, false, tiles_, [this](const std::string& id) {
            change([&](BackdropContent& b) { render::setPattern(b, id); });
        });
    }

    bool played_ = false;
    int tab_ = 0, group_ = 0;
    Scroll tabs_, rows_, tiles_, groups_, palettes_, first_, second_, third_;
    float length_ = 0;
};

}  // namespace

PanelPtr addMedia(Desk& desk) { return std::make_unique<SourcePanel>(desk, Where::Main); }
PanelPtr addOverlay(Desk& desk) { return std::make_unique<SourcePanel>(desk, Where::Over); }
PanelPtr backdrops(Desk& desk) { return std::make_unique<GalleryPanel>(desk, Where::Main); }
PanelPtr backdrop(Desk& desk) { return std::make_unique<BackdropPanel>(desk); }

}  // namespace kortavo::ui::panels
