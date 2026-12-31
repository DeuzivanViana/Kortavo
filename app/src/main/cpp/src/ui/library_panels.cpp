// The pages at the left of a computer's window that have no counterpart on a phone, where the same is behind buttons.
#include <algorithm>

#include "edit/cuts.h"
#include "edit/operations.h"
#include "engine/samples.h"
#include "render/catalog.h"
#include "timeline/properties.h"
#include "ui/panels.h"
#include "ui/tool_bar.h"
#include "ui/tools.h"

namespace kortavo::ui::panels {
namespace {

using engine::SampleKind;
using timeline::Clip;
using timeline::ClipId;
using timeline::Project;
using timeline::TrackKind;

constexpr Micros kLayer = 3 * kSecond;

// The selected clip, when it has a picture to change.
const Clip* clipToChange(const studio::Session& session) {
    const Clip* clip = session.selected();
    return clip == nullptr || clip->as<timeline::CameraContent>() != nullptr || session.project().trackOf(clip->id)->kind == TrackKind::Audio ? nullptr : clip;
}

// Changes the selected clip, or a new layer that works on everything below it.
void changeOrAdd(Desk& desk, const std::function<void(Clip&)>& change, PanelPtr (*panel)(Desk&)) {
    studio::Session& session = desk.session();
    const Clip* clip = clipToChange(session);
    ClipId id = clip == nullptr ? ClipId::None : clip->id;
    const bool isNew = clip == nullptr;
    session.change([&](Project& project) {
        if (isNew) id = edit::addClip(project, timeline::EffectContent{}, session.playhead(), kLayer);
        change(*project.clip(id));
    });
    session.select(id);
    if (isNew) session.say("Added as a layer over everything. Select a clip first to change that one alone");
    desk.open(panel(desk));
}

// ---------------------------------------------------------------- entries of a catalog

struct Catalog {
    std::string_view title;
    SampleKind kind;
    std::span<const std::string_view> groups;
    std::vector<Tile> (*tiles)(int group);  // 0: all
    void (*pick)(Desk& desk, const std::string& id);
};

class CatalogPanel final : public Panel {
public:
    CatalogPanel(Desk& desk, const Catalog& catalog) : Panel(desk), catalog_(catalog), front_(host(), catalog.kind) {}

    std::string_view title() const override { return catalog_.title; }

    void draw(Painter& p, Rect rect) override {
        if (!catalog_.groups.empty()) {
            std::vector<std::string_view> names{"All"};
            names.insert(names.end(), catalog_.groups.begin(), catalog_.groups.end());
            p.chips(rect.cutTop(p.u(34)), names, group_, groups_, [this](int i) {
                group_ = i;
                scroll_ = {};
            });
            rect.cutTop(p.u(6));
        }
        front_.draw(p, rect, catalog_.tiles(group_), "-", false, group_ == 0, scroll_, [this](const std::string& id) { catalog_.pick(desk_, id); });
    }

private:
    const Catalog catalog_;
    Front front_;
    int group_ = 0;
    Scroll groups_, scroll_;
};

template <typename Entries>
std::vector<Tile> tilesIn(const Entries& entries, int group) {
    std::vector<Tile> tiles;
    for (const auto& entry : entries) {
        if (group == 0 || static_cast<int>(entry.group) == group - 1) tiles.push_back({entry.id, entry.label});
    }
    return tiles;
}

void useEffect(Desk& desk, const std::string& id) {
    const Clip* clip = clipToChange(desk.session());
    if (clip != nullptr && clip->look.effects.size() >= timeline::kMostEffects) return desk.session().say("A clip can have eight effects");
    changeOrAdd(desk, [&](Clip& c) { c.look.effects.push_back(render::makeEffect(id)); }, effect);
}

void useFilter(Desk& desk, const std::string& id) {
    changeOrAdd(desk, [&](Clip& c) { c.look.filter.id = id; }, filter);
}

// The clip whose end is the cut that is meant: that of the selected clip, or the nearest on the main track.
ClipId cutToChange(const studio::Session& session) {
    const Project& project = session.project();
    if (session.selected() != nullptr && edit::longestTransition(project, session.selection()) > 0) return session.selection();
    ClipId nearest = ClipId::None;
    Micros distance = 0;
    for (const Clip& clip : project.main().clips) {
        const Micros away = std::abs(clip.end() - session.playhead());
        if (edit::longestTransition(project, clip.id) <= 0 || (nearest != ClipId::None && away >= distance)) continue;
        nearest = clip.id;
        distance = away;
    }
    return nearest;
}

void useTransition(Desk& desk, const std::string& id) {
    studio::Session& session = desk.session();
    const ClipId clip = cutToChange(session);
    if (clip == ClipId::None) return session.say("A transition needs two clips side by side");
    session.change([&](Project& project) { edit::setTransition(project, clip, id, edit::transitionTimeOf(*project.clip(clip))); });
    session.select(clip);
    desk.open(transition(desk));
    const Clip& changed = *session.selected();
    session.seek(changed.end() - changed.transitionTime / 2 - kSecond / 3);
    session.play();
}

// ---------------------------------------------------------------- texts

class TextsPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Text"; }

    void draw(Painter& p, Rect rect) override {
        p.button(rect.cutTop(p.u(size::button)), "Add text", [this] { addTo(desk_, TrackKind::Text); }, ButtonStyle::Accent, Icon::Add);
        rect.cutTop(p.u(8));
        std::vector<Tile> tiles;
        for (const render::TextPresetEntry& entry : render::textPresets()) {
            if (!render::isSpokenLook(entry)) tiles.push_back({entry.id, entry.label});
        }
        looks_.draw(p, rect, tiles, "-", false, true, scroll_, [this](const std::string& id) { add(id); });
    }

private:
    void add(const std::string& id) {
        session().pause();
        const render::TextPresetEntry* look = render::findTextPreset(id);
        if (look == nullptr) return;
        ClipId added = ClipId::None;
        session().change([&](Project& project) {
            timeline::TextContent content{.text = kNewText, .style = {.shadow = 0.05f}, .karaoke = {}, .words = {}};
            added = edit::addClip(project, std::move(content), session().playhead(), kLayer);
            Clip& clip = *project.clip(added);
            look->apply(*clip.as<timeline::TextContent>(), clip.look.motion);
        });
        session().select(added);
        desk_.open(text(desk_, true));
    }

    Front looks_{host(), SampleKind::TextPreset};
    Scroll scroll_;
};

// ---------------------------------------------------------------- what is a list of ways to go on

struct Way {
    Icon icon;
    std::string_view name, about;
    void (*run)(Desk&);
};

class WaysPanel final : public Panel {
public:
    WaysPanel(Desk& desk, std::string_view title, std::span<const Way> ways) : Panel(desk), title_(title), ways_(ways) {}

    std::string_view title() const override { return title_; }

    void draw(Painter& p, Rect rect) override {
        Column rows(p, rect, scroll_, length_);
        for (const Way& way : ways_) {
            const Rect row = rows.row(58).inset(0, p.u(3));
            drawEntry(p, row, way.icon, way.name, way.about, [this, &way] { way.run(desk_); });
            p.answer(row, p.u(radius::medium));
        }
    }

private:
    const std::string_view title_;
    const std::span<const Way> ways_;
    Scroll scroll_;
    float length_ = 0;
};

template <PanelPtr (*make)(Desk&)>
void go(Desk& desk) {
    desk.open(make(desk));
}

constexpr Way kSounds[] = {
    {Icon::Import, "Import sound", "Music and effects from your files", [](Desk& desk) { addTo(desk, TrackKind::Audio); }},
    {Icon::Voice, "Record your voice", "While the movie plays", go<voice>},
    {Icon::Beat, "Auto beat", "Marks on the beats of the music", go<rhythm>},
};

constexpr Way kMore[] = {
    {Icon::Adjust, "Adjustment layer", "Colors of everything below it", [](Desk& desk) {
         desk.session().select(ClipId::None);
         changeOrAdd(desk, [](Clip&) {}, adjust);
     }},
    {Icon::Camera, "Camera", "Flies through the layers in space", [](Desk& desk) {
         desk.session().select(ClipId::None);
         pressTool(desk, Icon::Camera);
     }},
    {Icon::Body, "3D models", "Bodies, and files with models", go<bodies>},
    {Icon::Ratio, "Format", "The shape and the background of the movie", go<canvas>},
    {Icon::Replace, "Swap media", "Other videos in the same edit", go<swapMedia>},
};

}  // namespace

PanelPtr texts(Desk& desk) { return std::make_unique<TextsPanel>(desk); }
PanelPtr sounds(Desk& desk) { return std::make_unique<WaysPanel>(desk, "Audio", kSounds); }
PanelPtr more(Desk& desk) { return std::make_unique<WaysPanel>(desk, "More", kMore); }
PanelPtr effects(Desk& desk) {
    return std::make_unique<CatalogPanel>(desk, Catalog{"Effects", SampleKind::Effect, render::effectGroups(), [](int group) { return tilesIn(render::effects(), group); }, useEffect});
}
PanelPtr filters(Desk& desk) {
    return std::make_unique<CatalogPanel>(desk, Catalog{"Filters", SampleKind::Filter, render::filterGroups(), [](int group) { return tilesIn(render::filters(), group); }, useFilter});
}
PanelPtr transitions(Desk& desk) {
    return std::make_unique<CatalogPanel>(desk, Catalog{"Transitions", SampleKind::Transition, render::transitionGroups(), [](int group) { return tilesIn(render::transitions(), group); }, useTransition});
}

}  // namespace kortavo::ui::panels
