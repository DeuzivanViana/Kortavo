#include <array>

#include "captions/caption_track.h"
#include "render/catalog.h"
#include "studio/font_import.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::TextContent;
using timeline::TextStyle;

bool isPlaceholder(const std::string& text) { return text == kNewText || text == captions::kToBeWritten; }

// What a text says and how it looks. Captions all look the same, so a change of one goes to every one.
class TextPanel final : public ClipPanel {
public:
    TextPanel(Desk& desk, bool writing) : ClipPanel(desk), field_(isPlaceholder(content().text) ? std::string() : content().text, true), tab_(writing ? Tab::Write : Tab::Ready) {}

    std::string_view title() const override { return isCaption() ? "Style of the captions" : "Text"; }
    float height() const override { return tab_ == Tab::Write ? 190 : tab_ == Tab::Words ? 300 + kMarkRow * static_cast<float>(markRows()) : 300; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<TextContent>() != nullptr; }
    bool wantsKeyboard() const override { return tab_ == Tab::Write; }

    void onText(std::string_view text) override {
        if (tab_ != Tab::Write) return;
        field_.insert(text);
        store();
    }
    bool onKey(Key key) override {
        if (tab_ != Tab::Write || !field_.onKey(key)) return false;
        store();
        return true;
    }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 7> kTabs{"Write", "Ready", "Font", "Animation", "Color", "Style", "Words"};
        p.chips(rect.cutTop(p.u(32)), kTabs, static_cast<int>(tab_), tabs_, [this](int i) {
            session().release();
            // Has a panel of its own, which other clips have too.
            if (static_cast<Tab>(i) == Tab::Animation) return desk_.open(animation(desk_));
            tab_ = static_cast<Tab>(i);
            scroll_ = {};
        });
        rect.cutTop(p.u(8));
        switch (tab_) {
            case Tab::Write: field_.draw(p, rect, "Type here"); break;
            case Tab::Ready:
                ready_.draw(p, rect, readyTiles(), "-", false, true, scroll_, [this](const std::string& id) { useReady(id); });
                break;
            case Tab::Style: drawStyle(p, rect); break;
            case Tab::Font:
                drawFonts(p, rect);
                break;
            case Tab::Color: drawColorRows(p, rect); break;
            case Tab::Words: drawKaraoke(p, rect); break;
            case Tab::Animation: break;
        }
    }

private:
    enum class Tab { Write, Ready, Font, Animation, Color, Style, Words };
    static constexpr float kMarkRow = 38;

    const TextContent& content() const { return *clip().as<TextContent>(); }
    const TextStyle& style() const { return content().style; }
    bool isCaption() const { return session().project().trackOf(clip().id)->kind == timeline::TrackKind::Caption; }

    void store() {
        session().tweak("write", [this](Clip& c, Micros) {
            auto* text = c.as<TextContent>();
            text->text = field_.text();
            text->words.clear();  // their times belonged to the old ones
        });
    }

    // A change of the style that ends at once.
    void set(const std::function<void(TextContent&)>& change) const {
        session().change([&](timeline::Project& project) {
            change(*project.clip(clip().id)->as<TextContent>());
            shareStyle(project);
        });
    }
    void shareStyle(timeline::Project& project) const { captions::shareStyle(project, clip().id); }
    // A whole look with its movement, shown at once.
    void useReady(const std::string& id) const {
        const render::TextPresetEntry* preset = render::findTextPreset(id);
        session().change([&](timeline::Project& project) {
            Clip& c = *project.clip(clip().id);
            const float blur = c.look.motion.blur;  // a look says nothing about it
            preset->apply(*c.as<TextContent>(), c.look.motion);
            c.look.motion.blur = blur;
            shareStyle(project);
        });
        session().seek(clip().start);
        session().play();
    }
    void tuneStyle(Painter& p, const Rect& rect, std::string_view name, float value, const SliderRange& range, float TextStyle::* member) const {
        studio::Session& session = this->session();
        const float whole = range.to > 1 ? 1 : range.to;
        p.slider(rect, name, value, range, partOf(value, whole),
                 [this, &session, member, what = std::string(name)](float to) {
                     session.tweakProject(what, [&](timeline::Project& project) {
                         project.clip(session.selection())->as<TextContent>()->style.*member = to;
                         shareStyle(project);
                     });
                 },
                 [&session] { session.release(); });
    }

    void drawStyle(Painter& p, const Rect& rect) {
        const TextStyle& s = style();
        Column rows(p, rect, scroll_, length_);
        Rect line = rows.row(42).inset(0, p.u(3));
        const float gap = p.u(6), width = (line.w - 5 * gap) / 6;
        const auto option = [&](std::string_view label, bool on, std::function<void(TextStyle&)> change) {
            p.chip(line.cutLeft(width), label, on, [this, change = std::move(change)] { set([&](TextContent& text) { change(text.style); }); });
            line.cutLeft(gap);
        };
        option("B", s.bold, [](TextStyle& t) { t.bold = !t.bold; });
        option("I", s.italic, [](TextStyle& t) { t.italic = !t.italic; });
        option("AA", s.uppercase, [](TextStyle& t) { t.uppercase = !t.uppercase; });
        option("L", s.align == timeline::Align::Left, [](TextStyle& t) { t.align = timeline::Align::Left; });
        option("C", s.align == timeline::Align::Center, [](TextStyle& t) { t.align = timeline::Align::Center; });
        option("R", s.align == timeline::Align::Right, [](TextStyle& t) { t.align = timeline::Align::Right; });
        tuneStyle(p, rows.row(), "Size", s.size, {0.015f, 0.25f, 0.06f}, &TextStyle::size);
        tuneStyle(p, rows.row(), "Outline", s.outline, {0, 0.25f, 0}, &TextStyle::outline);
        tuneStyle(p, rows.row(), "Shadow", s.shadow, {0, 0.2f, 0}, &TextStyle::shadow);
        tuneStyle(p, rows.row(), "Glow", s.glow, {0, 0.6f, 0}, &TextStyle::glow);
        tuneStyle(p, rows.row(), "Lines", s.lineSpacing, {0.8f, 2, 1.15f}, &TextStyle::lineSpacing);
    }

    // Those of the user first, which can be deleted where they stand alone.
    void drawFonts(Painter& p, Rect rect) {
        static constexpr std::array<std::string_view, 2> kWhich{"All", "Imported"};
        Rect bar = rect.cutTop(p.u(34));
        p.button(bar.cutRight(p.u(92)), "Import", [this] { importFonts(); }, ButtonStyle::Plain, Icon::Import);
        bar.cutRight(p.u(8));
        p.chips(bar, kWhich, onlyImported_ ? 1 : 0, which_, [this](int i) {
            onlyImported_ = i == 1;
            scroll_ = {};
        });
        rect.cutTop(p.u(6));
        const std::vector<storage::UserFont> imported = session().tools().fonts.all();
        std::vector<Tile> tiles;
        for (const storage::UserFont& font : imported) tiles.push_back({font.id, font.name});
        const auto use = [this](const std::string& id) { set([&](TextContent& text) { text.style.font = id; }); };
        if (!onlyImported_) {
            const std::vector<Tile> ready = tilesOf(render::fonts());
            tiles.insert(tiles.end(), ready.begin(), ready.end());
            fonts_.draw(p, rect, tiles, style().font, false, true, scroll_, use);
        } else if (tiles.empty()) {
            p.paragraph(rect.inset(p.u(12), p.u(16)), "Import a TTF or OTF file, or a ZIP of them. They are here in every project.", Font::Small, color::muted);
        } else {
            drawTiles(p, rect, host().samples(), engine::SampleKind::Font, tiles, style().font, false, scroll_, use, false, [this](const std::string& id) { askToDelete(id); });
        }
    }

    void importFonts() const {
        Host& host = this->host();
        host.tools().phone.pick(studio::PickKind::Fonts, true, [&host, &session = session(), life = session().life(), id = clip().id](std::vector<studio::PickedFile> files) {
            if (life.expired()) return;
            studio::importFonts(host.tools(), host.worker(), std::move(files), [&host, &session, id](const studio::ImportedFonts& imported) {
                if (!imported.problem.empty()) host.say(imported.problem);
                else if (imported.ids.size() > 1) host.say(std::to_string(imported.ids.size()) + " fonts imported");
                const Clip* clip = session.project().clip(id);
                if (imported.ids.size() != 1 || clip == nullptr || clip->as<TextContent>() == nullptr) return;
                session.change([&](timeline::Project& project) {
                    project.clip(id)->as<TextContent>()->style.font = imported.ids.front();
                    captions::shareStyle(project, id);
                });
            });
        });
    }

    void askToDelete(const std::string& id) const {
        for (const storage::UserFont& font : session().tools().fonts.all()) {
            if (font.id != id) continue;
            host().ask(Dialog::confirm("Delete \"" + font.name + "\"?", "Texts that use it, in any project, are shown in the standard font.", "Delete", [&host = host(), id] {
                if (const Status status = host.tools().fonts.remove(id); !status.ok()) host.say(status.message());
            }));
        }
    }

    void drawColorRows(Painter& p, const Rect& rect) {
        Column rows(p, rect, scroll_, length_);
        colorRow(p, rows, "Text", style().color, letters_, [](TextStyle& s, Color c) { s.color = c; });
        colorRow(p, rows, "Outline", style().outlineColor, outline_, [](TextStyle& s, Color c) {
            s.outlineColor = c;
            if (s.outline == 0) s.outline = 0.09f;
        });
        const bool blends = style().second.a > 0;
        p.toggle(rows.row(), "Second color below", blends, [this, blends] { set([blends](TextContent& t) { t.style.second = blends ? t.style.second.withAlpha(0) : Color::fromHex(0xFF6FA5); }); });
        if (blends) colorRow(p, rows, "Below", style().second, second_, [](TextStyle& s, Color c) { s.second = c; });
        colorRow(p, rows, "Glow", style().glowColor, glow_, [](TextStyle& s, Color c) {
            s.glowColor = c;
            if (s.glow == 0) s.glow = 0.3f;
        });
        colorRow(p, rows, "Shadow", style().shadowColor, shadow_, [](TextStyle& s, Color c) {
            s.shadowColor = c;
            if (s.shadow == 0) s.shadow = 0.06f;
        });
        const bool hasBox = style().box.a > 0;
        p.toggle(rows.row(), "Box behind the text", hasBox, [this, hasBox] { set([hasBox](TextContent& t) { t.style.box = t.style.box.withAlpha(hasBox ? 0.0f : 0.7f); }); });
        if (hasBox) colorRow(p, rows, "Box", style().box, box_, [](TextStyle& s, Color c) { s.box = c.withAlpha(0.7f); });
    }
    void colorRow(Painter& p, Column& rows, std::string_view name, Color current, Scroll& scroll, void (*change)(TextStyle&, Color)) const {
        Rect row = rows.row(46);
        p.label(row.cutLeft(p.u(64)), name, Font::Body, color::muted);
        drawColors(p, desk_, row, current, scroll, [this, change](Color to) { set([&](TextContent& text) { change(text.style, to); }); });
    }

    // In captions first those about the word being said.
    std::vector<Tile> readyTiles() const {
        std::vector<Tile> tiles;
        for (const bool spoken : {isCaption(), !isCaption()}) {
            for (const render::TextPresetEntry& entry : render::textPresets()) {
                if (render::isSpokenLook(entry) == spoken) tiles.push_back({entry.id, entry.label});
            }
        }
        return tiles;
    }

    int markRows() const {
        const render::SpokenMark& mark = render::spokenWay(content().karaoke).mark;
        return (mark.corner >= 0) + mark.hasRoom + mark.hasLine;
    }

    void drawKaraoke(Painter& p, Rect rect) {
        drawColors(p, desk_, rect.cutTop(p.u(46)), style().highlight, letters_, [this](Color to) { set([to](TextContent& text) { text.style.highlight = to; }); });
        const render::SpokenMark& mark = render::spokenWay(content().karaoke).mark;
        if (mark.corner >= 0) tuneStyle(p, rect.cutTop(p.u(kMarkRow)), "Corners", style().markCorner < 0 ? mark.corner : style().markCorner, {0, 1, mark.corner}, &TextStyle::markCorner);
        if (mark.hasRoom) tuneStyle(p, rect.cutTop(p.u(kMarkRow)), "Mark size", style().markSize, {0, 2.5f, 1}, &TextStyle::markSize);
        if (mark.hasLine) tuneStyle(p, rect.cutTop(p.u(kMarkRow)), "Thickness", style().markLine, {0.3f, 3, 1}, &TextStyle::markLine);
        if (content().words.empty()) p.paragraph(rect.cutBottom(p.u(32)), "The time is shared among the words by their length. Captions made from the sound have exact times.", Font::Small, color::faint);
        spoken_.draw(p, rect, tilesOf(render::spokenWays()), render::spokenWay(content().karaoke).id, false, true, scroll_, [this](const std::string& id) {
            set([&](TextContent& text) { text.karaoke = render::findSpokenWay(id)->karaoke; });
        });
    }

    TextField field_;
    Tab tab_;
    Front ready_{host(), engine::SampleKind::TextPreset}, fonts_{host(), engine::SampleKind::Font}, spoken_{host(), engine::SampleKind::Spoken};
    bool onlyImported_ = false;
    Scroll which_, tabs_, scroll_, letters_, second_, outline_, glow_, shadow_, box_;
    float length_ = 0;
};

}  // namespace

PanelPtr text(Desk& desk, bool writing) { return std::make_unique<TextPanel>(desk, writing); }

}  // namespace kortavo::ui::panels
