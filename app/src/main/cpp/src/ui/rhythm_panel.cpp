#include <array>
#include <cmath>

#include "edit/markers.h"
#include "studio/rhythm.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

// Finds the beat of the music, or of the selected clip, puts marks on it, and cuts the track of the selected picture by them.
class RhythmPanel final : public Panel {
public:
    explicit RhythmPanel(Desk& desk) : Panel(desk) {
        const timeline::Clip* clip = session().selected();
        if (clip == nullptr) return;
        const timeline::Track& track = *session().project().trackOf(clip->id);
        // Pictures are cut to music, and not the music itself.
        if (track.kind != timeline::TrackKind::Audio) layer_ = track.id;
        if (track.kind == timeline::TrackKind::Audio || timeline::makesSound(session().project(), *clip)) only_ = clip->id;
    }

    std::string_view title() const override { return "Auto beat"; }
    float height() const override { return 262; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 4> kSteps{"Every beat", "Every second", "Every bar", "Strong hits"};  // as audio::RhythmStep
        p.chips(rect.cutTop(p.u(36)).inset(0, p.u(1)), kSteps, static_cast<int>(step_), chips_, [this](int i) {
            step_ = static_cast<audio::RhythmStep>(i);
            if (rhythm_) mark();
        });
        const size_t marks = session().project().markers.size();
        std::string about = only_ == timeline::ClipId::None ? "Marks go on the beat of your music. Clips stick to them." : "Listens only to this sound. Clips stick to the marks.";
        if (rhythm_) about = (rhythm_->tempo > 0 ? std::to_string(std::lround(rhythm_->tempo)) + " beats a minute  \u00B7  " : "No steady beat: marks on the hits  \u00B7  ") + std::to_string(marks) + (marks == 1 ? " mark" : " marks");
        p.label(rect.cutTop(p.u(38)), about, Font::Small, color::muted);
        p.button(rect.cutTop(p.u(42)), rhythm_ ? "Listen again" : "Find the beat", [this] { listen(); }, rhythm_ ? ButtonStyle::Plain : ButtonStyle::Accent, Icon::Beat);
        rect.cutTop(p.u(8));
        Rect row = rect.cutTop(p.u(42));
        const float half = (row.w - p.u(8)) / 2;
        p.button(row.cutLeft(half), "Cut at marks", [this] { byMarks(edit::cutAtMarkers, " cuts made", "No mark lies inside of a clip"); }, ButtonStyle::Plain, Icon::Split);
        p.button(row.cutRight(half), "Clips to marks", [this] { byMarks(edit::fitToMarkers, " clips change with the marks", "No clip is long enough to get to a mark"); }, ButtonStyle::Plain, Icon::Film);
        rect.cutTop(p.u(8));
        p.button(rect.cutTop(p.u(38)), "Clear marks", [this] { studio::clearMarks(session()); }, ButtonStyle::Plain, Icon::Delete);
    }

private:
    void listen() {
        // The panel may be closed before the answer comes.
        studio::findRhythm(session(), host().worker(), only_, [this, life = std::weak_ptr<bool>(life_), &session = session(), step = step_](std::shared_ptr<const audio::Rhythm> rhythm) {
            studio::markRhythm(session, *rhythm, life.expired() ? step : step_);
            if (!life.expired()) rhythm_ = std::move(rhythm);
        });
    }

    void mark() { studio::markRhythm(session(), *rhythm_, step_); }

    void byMarks(int (*work)(timeline::Project&, timeline::TrackId), std::string_view done, std::string_view nothing) {
        if (session().project().markers.empty()) return session().say("Find the beat first, or tap the head of the playhead to mark a moment");
        session().pause();
        int count = 0;
        session().change([&](timeline::Project& project) { count = work(project, layer_); });
        session().say(count == 0 ? std::string(nothing) : std::to_string(count) + std::string(done));
    }

    timeline::ClipId only_ = timeline::ClipId::None;
    timeline::TrackId layer_ = timeline::TrackId::None;  // none: the main one
    audio::RhythmStep step_ = audio::RhythmStep::EveryBeat;
    std::shared_ptr<const audio::Rhythm> rhythm_;
    std::shared_ptr<bool> life_ = std::make_shared<bool>();
    Scroll chips_;
};

}  // namespace

PanelPtr rhythm(Desk& desk) { return std::make_unique<RhythmPanel>(desk); }

}  // namespace kortavo::ui::panels
