#include <algorithm>
#include <array>

#include "captions/caption_track.h"
#include "captions/languages.h"
#include "captions/speech_model.h"
#include "captions/spoken_language.h"
#include "studio/captioning.h"
#include "ui/panels.h"
#include "ui/transcription_progress.h"

namespace kortavo::ui::panels {
namespace {

using timeline::TrackKind;

// Asks before captions the user has are thrown away.
void replace(Host& host, bool any, std::function<void()> action) {
    if (!any) action();
    else host.ask(Dialog::confirm("Replace the captions?", "The ones there are now go. Undo brings them back.", "Replace", std::move(action)));
}

void startWriting(Host& host, studio::Session& session, const std::shared_ptr<captions::Transcriber>& transcriber, const captions::Request& request, timeline::ClipId only) {
    auto watch = studio::transcribe(session, host.worker(), transcriber, request, only);
    host.showWork(std::make_unique<TranscriptionProgress>(std::move(watch), transcriber->writesText()));
}

// The selected clip, when there is something to hear in it: then only that is listened to.
timeline::ClipId heardAlone(const studio::Session& session) {
    const timeline::Clip* clip = session.selected();
    return clip != nullptr && timeline::makesSound(session.project(), *clip) ? clip->id : timeline::ClipId::None;
}

// How many words are on the screen at once. `chosen` gets the number, 0 for whole phrases.
void drawWordChoice(Painter& p, Rect row, int current, Scroll& scroll, const std::function<void(int)>& chosen) {
    static constexpr std::array<std::string_view, 6> kNames{"1", "2", "3", "4", "5 words", "Phrase"};
    constexpr int kMost = static_cast<int>(kNames.size()) - 1;
    p.label(row.cutLeft(p.u(72)), "At a time", Font::Small, color::muted);
    p.chips(row, kNames, current < 1 || current > kMost ? kMost : current - 1, scroll, [chosen](int i) { chosen(i == kMost ? 0 : i + 1); });
}

// ---------------------------------------------------------------- all captions

class CaptionPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Captions"; }
    float height() const override { return 330; }

    void draw(Painter& p, Rect rect) override {
        const std::vector<std::string> languages = captions::languagesOf(session().project());
        if (std::find(languages.begin(), languages.end(), language_) == languages.end()) language_ = languages.empty() ? "" : languages.front();

        Rect buttons = rect.cutTop(p.u(50));
        const float gap = p.u(8), width = (buttons.w - 4 * gap) / 5;
        const auto button = [&](Icon icon, std::string_view label, Painter::Action action, bool first = false) {
            p.tile(buttons.cutLeft(width), icon, label, first, std::move(action));
            buttons.cutLeft(gap);
        };
        button(Icon::Add, "Add", [this] { add(); }, true);
        button(Icon::Style, "Style", [this] { restyle([](Desk& desk) { return ui::panels::text(desk, false); }); });
        button(Icon::Animation, "Motion", [this] { restyle(animation); });
        button(Icon::Import, "Import", [this] { import(); });
        button(Icon::Export, "Export", [this] { chooseFormat(); });
        rect.cutTop(p.u(8));
        if (!languages.empty()) {
            drawLanguages(p, rect.cutTop(p.u(34)), languages);
            rect.cutTop(p.u(6));
            if (captions::writesSpaces(language_)) {
                drawWordChoice(p, rect.cutTop(p.u(34)), static_cast<int>(captions::wordsAtOnce(session().project(), language_)), words_, [this](int words) { cutAgain(words); });
                rect.cutTop(p.u(6));
            }
        }

        Column rows(p, rect, scroll_, length_);
        if (only_ != timeline::ClipId::None) p.label(rows.row(24), "Listens only to the selected layer", Font::Small, color::faint);
        for (const auto& transcriber : session().tools().transcribers) {
            drawEntry(p, rows.row(56).inset(0, p.u(3)), transcriber->needsModel() ? Icon::Caption : Icon::Listen, transcriber->name(), transcriber->description(), [this, transcriber] { listen(transcriber); });
        }
        for (const timeline::Track& track : session().project().tracks) {
            if (track.kind != TrackKind::Caption || track.language != language_) continue;
            for (const timeline::Clip& clip : track.clips) drawCaption(p, rows.row(36), clip);
        }
    }

private:
    void drawLanguages(Painter& p, Rect rect, const std::vector<std::string>& languages) {
        if (languages.size() > 1) p.iconButton(rect.cutRight(p.u(34)), Icon::Delete, [this] { session().change([this](timeline::Project& project) { captions::removeLanguage(project, language_); }); }, color::muted);
        std::vector<std::string_view> names;
        for (const std::string& code : languages) names.push_back(captions::languageName(code));
        names.push_back("+ Language");
        const auto current = std::find(languages.begin(), languages.end(), language_) - languages.begin();
        p.chips(rect, names, static_cast<int>(current), chips_, [this, languages](int i) {
            if (static_cast<size_t>(i) < languages.size()) language_ = languages[static_cast<size_t>(i)];
            else desk_.open(translate(desk_, language_));
        });
    }

    void drawCaption(Painter& p, const Rect& row, const timeline::Clip& clip) {
        if (!p.visible(row)) return;
        if (clip.covers(session().playhead())) p.canvas.fill(row, color::raised, p.u(radius::small));
        Rect inner = row.inset(p.u(8), 0);
        const std::string& text = clip.as<timeline::TextContent>()->text;
        const bool blank = text.empty() || text == captions::kToBeWritten;
        p.label(inner.cutLeft(p.u(58)), preciseClockText(clip.start), Font::Small, color::muted);
        p.label(inner, blank ? "Tap to write" : text, Font::Body, blank ? color::faint : color::text);
        p.onTap(row, [this, id = clip.id, start = clip.start] {
            session().seek(start);
            session().select(id);
            desk_.open(ui::panels::text(desk_, true));
        });
    }

    // The caption at the playhead, or the first one.
    const timeline::Clip* nearest() const {
        const timeline::Clip* first = nullptr;
        for (const timeline::Track& track : session().project().tracks) {
            if (track.kind != TrackKind::Caption || track.language != language_ || track.clips.empty()) continue;
            if (const timeline::Clip* here = session().project().clipAt(track, session().playhead())) return here;
            if (first == nullptr) first = &track.clips.front();
        }
        return first;
    }

    void add() {
        const Micros at = session().playhead();
        session().change([&](timeline::Project& project) { captions::addToProject(project, {{at, at + 2 * kSecond, "", {}}}, false, language_); });
        if (const timeline::Clip* clip = nearest()) session().select(clip->id);
        desk_.open(ui::panels::text(desk_, true));
    }

    void cutAgain(int words) {
        session().tools().preferences.change([words](storage::Preferences& to) { to.captionWords = words; });
        session().change([&](timeline::Project& project) { captions::setWordsAtOnce(project, language_, words); });
    }

    // All of them, by one that is selected.
    void restyle(PanelPtr (*panel)(Desk&)) {
        const timeline::Clip* clip = nearest();
        if (clip == nullptr) return session().say("There are no captions yet");
        if (!clip->covers(session().playhead())) session().seek(clip->start);
        session().select(clip->id);
        desk_.open(panel(desk_));
    }

    void import() {
        session().tools().phone.pick(studio::PickKind::Subtitles, false, [&host = host(), &session = session(), life = session().life()](std::vector<studio::PickedFile> files) {
            if (files.empty() || life.expired()) return;
            const bool any = !captions::fromProject(session.project(), "").empty();
            replace(host, any, [&host, &session, file = files.front()] { studio::importSubtitles(session, host.worker(), file, true); });
        });
    }

    void listen(const std::shared_ptr<captions::Transcriber>& transcriber) {
        if (transcriber->needsModel()) return desk_.open(writeCaptions(desk_));
        replace(host(), !captions::languagesOf(session().project()).empty(),
                [&host = host(), &session = session(), transcriber, only = only_] { startWriting(host, session, transcriber, {}, only); });
    }

    void chooseFormat() {
        const auto choice = [this](std::string label, std::string extension) {
            return Dialog::Choice{std::move(label), Icon::Caption, [&session = session(), extension = std::move(extension), language = language_] { studio::exportSubtitles(session, extension, language); }};
        };
        host().ask(Dialog::menu("Export captions", {choice("SubRip (.srt)", ".srt"), choice("WebVTT (.vtt)", ".vtt")}));
    }

    const timeline::ClipId only_ = heardAlone(session());
    std::string language_;
    Scroll scroll_, chips_, words_;
    float length_ = 0;
};

// ---------------------------------------------------------------- captions written by a recognizer

class WritePanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return "Auto captions"; }
    float height() const override { return 330; }

    void draw(Painter& p, Rect rect) override {
        if (studio::hasModel(session().tools()) && !choosing_) drawWishes(p, rect);
        else drawModels(p, rect);
    }

private:
    storage::PreferencesFile& preferences() const { return session().tools().preferences; }

    bool hasAudioLayers() const {
        const std::vector<timeline::Track>& tracks = session().project().tracks;
        return std::any_of(tracks.begin(), tracks.end(), [](const timeline::Track& track) { return track.kind == TrackKind::Audio && !track.clips.empty(); });
    }

    void drawWishes(Painter& p, Rect rect) {
        const storage::Preferences& now = preferences().get();
        p.button(rect.cutBottom(p.u(size::button)), "Write them", [this] { write(); }, ButtonStyle::Accent, Icon::Caption);
        rect.cutBottom(p.u(8));
        Column rows(p, rect, scroll_, length_);
        p.label(rows.row(28), "Spoken language", Font::Small, color::muted);
        std::vector<captions::Language> choices{{captions::kPortugueseOrEnglish, "Português or English"}, {"auto", "Any language"}};
        choices.insert(choices.end(), captions::languages().begin(), captions::languages().end());
        std::vector<std::string_view> names;
        int current = 0;
        const std::string spoken = studio::spokenLanguage(session().tools());
        for (const captions::Language& choice : choices) {
            if (choice.code == spoken) current = static_cast<int>(names.size());
            names.push_back(choice.name);
        }
        p.chips(rows.row(36).inset(0, p.u(1)), names, current, languages_, [this, choices](int i) {
            preferences().change([&](storage::Preferences& to) { to.speechLanguage = std::string(choices[static_cast<size_t>(i)].code); });
        });
        if (current < 2) p.label(rows.row(24), "The language is found out by listening, also when it changes", Font::Small, color::faint);
        drawWordChoice(p, rows.row(40).inset(0, p.u(3)), now.captionWords, words_, [this](int words) { preferences().change([words](storage::Preferences& to) { to.captionWords = words; }); });
        if (only_ != timeline::ClipId::None) {
            p.label(rows.row(24), "Listens only to the selected layer", Font::Small, color::faint);
        } else if (hasAudioLayers()) {
            p.toggle(rows.row(48), "Listen to audio layers too", now.captionAudioLayers, [this] { preferences().change([](storage::Preferences& to) { to.captionAudioLayers = !to.captionAudioLayers; }); });
        }
        p.toggle(rows.row(48), "English translation too", now.speechToEnglish, [this] { preferences().change([](storage::Preferences& to) { to.speechToEnglish = !to.speechToEnglish; }); });
        const Rect about = rows.row(52);
        p.paragraph(about, "Other languages: + Language in the captions. All is done on this phone. A long movie takes a while.", Font::Small, color::muted);
        p.button(rows.row(38).inset(0, p.u(1)), "Another model", [this] { choosing_ = true; });
    }

    void drawModels(Painter& p, Rect rect) {
        Rect buttons = rect.cutBottom(p.u(size::button));
        const float half = (buttons.w - p.u(8)) / 2;
        p.button(buttons.cutLeft(half), "I have a file", [this] { choose(); }, ButtonStyle::Plain, Icon::Import);
        p.button(buttons.cutRight(half), "In the browser", [this] {
            if (const Status status = session().tools().phone.openPage(std::string(captions::kModelPage)); !status.ok()) session().say(status);
        });
        rect.cutBottom(p.u(8));
        Column rows(p, rect, scroll_, length_);
        p.paragraph(rows.row(34), "It needs a speech model, once. Tap one to download it. What is said never leaves this phone.", Font::Small, color::muted);
        // First the ones that know the language the user speaks.
        const std::string spoken = studio::spokenLanguage(session().tools());
        for (const bool fitting : {true, false}) {
            for (const captions::SpeechModel& model : captions::speechModels()) {
                if ((spoken == "en" || model.many) != fitting) continue;
                drawEntry(p, rows.row(50).inset(0, p.u(3)), Icon::Save, std::string(model.name) + "  \u00B7  " + std::string(model.size), model.about, [this, &model] {
                    choosing_ = false;
                    studio::downloadModel(session(), host().worker(), model);
                });
            }
        }
    }

    void choose() {
        session().tools().phone.pick(studio::PickKind::Models, false, [&worker = host().worker(), &session = session(), life = session().life()](std::vector<studio::PickedFile> files) {
            if (!files.empty() && !life.expired()) studio::importModel(session, worker, files.front());
        });
        choosing_ = false;
    }

    void write() {
        const captions::Transcribers& all = session().tools().transcribers;
        const auto found = std::find_if(all.begin(), all.end(), [](const auto& transcriber) { return transcriber->needsModel(); });
        if (found == all.end()) return;
        const storage::Preferences& now = preferences().get();
        const captions::Request request{studio::spokenLanguage(session().tools()), now.speechToEnglish, now.captionWords};
        replace(host(), !captions::languagesOf(session().project()).empty(),
                [&host = host(), &session = session(), transcriber = *found, request, only = only_] { startWriting(host, session, transcriber, request, only); });
        desk_.open(captions(desk_));
    }

    const timeline::ClipId only_ = heardAlone(session());
    bool choosing_ = false;
    Scroll scroll_, languages_, words_;
    float length_ = 0;
};

// ---------------------------------------------------------------- another language

class TranslationPanel final : public Panel {
public:
    TranslationPanel(Desk& desk, std::string from) : Panel(desk), from_(std::move(from)), to_(from_ == "en" ? "es" : "en") {}

    std::string_view title() const override { return "Another language"; }
    float height() const override { return 250; }

    void draw(Painter& p, Rect rect) override {
        std::vector<std::string_view> names;
        int current = 0;
        for (const captions::Language& language : captions::languages()) {
            if (language.code == to_) current = static_cast<int>(names.size());
            names.push_back(language.name);
        }
        p.chips(rect.cutTop(p.u(34)), names, current, languages_, [this](int i) { to_ = captions::languages()[static_cast<size_t>(i)].code; });
        rect.cutTop(p.u(10));
        p.paragraph(rect.cutTop(p.u(56)), "Copy the lines, give them to any translator or assistant, copy the answer and paste it here. The times stay, and both languages are seen.",
                    Font::Small, color::muted);
        Rect buttons = rect.cutTop(p.u(44));
        const float gap = p.u(8), width = (buttons.w - gap) / 2;
        p.button(buttons.cutLeft(width), "1. Copy", [this] { studio::copyForTranslation(session(), from_, to_); }, ButtonStyle::Accent, Icon::Duplicate);
        buttons.cutLeft(gap);
        p.button(buttons, "2. Paste", [this] { paste(); }, ButtonStyle::Accent, Icon::Paste);
    }

private:
    void paste() {
        studio::pasteTranslation(session(), from_, to_);
        if (!captions::fromProject(session().project(), to_).empty()) desk_.open(captions(desk_));
    }

    std::string from_, to_;
    Scroll languages_;
};

}  // namespace

PanelPtr captions(Desk& desk) { return std::make_unique<CaptionPanel>(desk); }
PanelPtr writeCaptions(Desk& desk) { return std::make_unique<WritePanel>(desk); }
PanelPtr translate(Desk& desk, const std::string& from) { return std::make_unique<TranslationPanel>(desk, from); }

}  // namespace kortavo::ui::panels
