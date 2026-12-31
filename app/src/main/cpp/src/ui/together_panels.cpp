// Panels about the selected clip or, while several are chosen, about all of them.
#include <algorithm>
#include <map>

#include "captions/caption_track.h"
#include "edit/look_parts.h"
#include "edit/several.h"
#include "render/catalog.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::ClipId;
using timeline::Project;

// ---------------------------------------------------------------- the look of another clip

// A movement of letters or words has nothing to move in a picture.
void keepWhatFits(Clip& clip) {
    if (clip.as<timeline::TextContent>() != nullptr) return;
    timeline::Motion& motion = clip.look.motion;
    for (std::string* id : {&motion.in, &motion.out}) {
        const render::EntranceEntry* entry = render::findEntrance(*id);
        if (entry != nullptr && (entry->textOnly || entry->unit != render::Unit::Whole)) id->clear();
    }
    if (const render::LoopEntry* entry = render::findLoop(motion.loop); entry != nullptr && entry->unit != render::Unit::Whole) motion.loop.clear();
}

class PasteLookPanel final : public Panel {
public:
    explicit PasteLookPanel(Desk& desk) : Panel(desk) {
        // Where a clip lies is mostly its own: it is only pasted when asked for.
        for (const edit::LookPartEntry& entry : edit::lookParts()) wanted_[entry.part] = entry.part != edit::LookPart::Place && edit::isSet(entry, like());
    }

    std::string_view title() const override { return "Paste the look"; }
    float height() const override { return 330; }
    bool isAboutClip() const override { return true; }
    bool stillFits() const override { return session().copiedLook().has_value() && !session().targets().empty(); }

    void draw(Painter& p, Rect rect) override {
        const std::vector<const edit::LookPartEntry*> parts = partsHere();
        const size_t count = session().targets().size();
        const bool any = std::any_of(parts.begin(), parts.end(), [this](const auto* entry) { return wanted_[entry->part]; });
        p.button(rect.cutBottom(p.u(size::button)), count == 1 ? "Paste" : "Paste to " + std::to_string(count) + " clips", [this, any] {
            if (any) paste();
            else session().say("Turn on what shall be pasted");
        }, any ? ButtonStyle::Accent : ButtonStyle::Plain, Icon::Paste);
        rect.cutBottom(p.u(8));
        Column rows(p, rect, scroll_, length_);
        for (const edit::LookPartEntry* entry : parts) {
            const std::string label = std::string(entry->label) + (edit::isSet(*entry, like()) ? "" : " (none)");
            p.toggle(rows.row(), label, wanted_[entry->part], [this, part = entry->part] { wanted_[part] = !wanted_[part]; });
        }
        if (parts.empty()) p.paragraph(rows.row(60), "These clips have nothing in common with the one that was copied.", Font::Small, color::muted);
    }

private:
    const Clip& like() const { return *session().copiedLook(); }

    // Those the copied clip has, and at least one of the others can have.
    std::vector<const edit::LookPartEntry*> partsHere() const {
        const Project& project = session().project();
        std::vector<const edit::LookPartEntry*> parts;
        for (const edit::LookPartEntry& entry : edit::lookParts()) {
            if (entry.part == edit::LookPart::Text && like().as<timeline::TextContent>() == nullptr) continue;
            const std::vector<ClipId> targets = session().targets();
            if (std::any_of(targets.begin(), targets.end(), [&](ClipId id) { return project.clip(id) != nullptr && entry.fits(project, *project.clip(id)); })) parts.push_back(&entry);
        }
        return parts;
    }

    void paste() {
        const std::vector<const edit::LookPartEntry*> parts = partsHere();
        const std::vector<ClipId> targets = session().targets();
        const Clip from = like();
        session().change([&](Project& project) {
            for (const ClipId id : targets) {
                Clip* clip = project.clip(id);
                if (clip == nullptr) continue;
                for (const edit::LookPartEntry* entry : parts) {
                    if (wanted_[entry->part] && entry->fits(project, *clip)) entry->give(from, *clip);
                }
                keepWhatFits(*clip);
                captions::shareStyle(project, id);
            }
        });
        session().say(targets.size() == 1 ? "Pasted" : "Pasted to " + std::to_string(targets.size()) + " clips");
        desk_.closePanel();
    }

    std::map<edit::LookPart, bool> wanted_;
    Scroll scroll_;
    float length_ = 0;
};

// ---------------------------------------------------------------- volume and opacity

class LevelsPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Levels of the chosen clips"; }
    float height() const override { return 190; }
    bool isAboutClip() const override { return true; }
    bool stillFits() const override { return session().choosing() && !session().chosen().empty(); }

    void draw(Painter& p, Rect rect) override {
        drawLevel(p, rect.cutTop(p.u(Column::kRow)), edit::Level::Volume, "Volume", {0, 2, 1}, "None of them makes a sound");
        drawLevel(p, rect.cutTop(p.u(Column::kRow)), edit::Level::Opacity, "Opacity", {0, 1, 1}, "None of them is a picture");
        p.paragraph(rect.inset(0, p.u(4)), "All of them get the same. Where keyframes move it, this is the highest they reach.", Font::Small, color::faint);
    }

private:
    void drawLevel(Painter& p, const Rect& rect, edit::Level level, std::string_view name, const SliderRange& range, std::string_view none) const {
        studio::Session& session = this->session();
        const Project& project = session.project();
        // That of the first which has one stands for all.
        const timeline::Animated* first = nullptr;
        for (const ClipId id : session.chosen()) {
            if (first == nullptr && project.clip(id) != nullptr) first = edit::levelOf(project, *project.clip(id), level);
        }
        if (first == nullptr) return p.label(rect, none, Font::Body, color::faint);
        const float value = first->highest();
        p.slider(rect, name, value, range, percent(value),
                 [&session, level](float to) {
                     // From where it was when the finger came down: at 0 the movement would be lost.
                     session.drag([&](Project& changed) {
                         edit::setTogether(changed, session.chosen(), level, to);
                         return Status::success();
                     });
                 },
                 [&session] { session.release(); });
    }
};

}  // namespace

PanelPtr pasteLook(Desk& desk) { return std::make_unique<PasteLookPanel>(desk); }
PanelPtr levels(Desk& desk) { return std::make_unique<LevelsPanel>(desk); }

}  // namespace kortavo::ui::panels
