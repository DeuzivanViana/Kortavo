#include <algorithm>
#include <array>
#include <cstdio>

#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::VoiceCare;

std::string decibels(float value) {
    char text[16];
    std::snprintf(text, sizeof text, "%+.0f dB", value);
    return value > -0.5f && value < 0.5f ? "0 dB" : text;
}

// ---------------------------------------------------------------- noise, equalizer and compressor

class CleanVoicePanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Clean voice"; }
    float height() const override { return 296; }
    bool stillFits() const override { return ClipPanel::stillFits() && clip().as<timeline::MediaContent>() != nullptr; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 4> kNames{"Off", "Voice", "Noisy place", "Radio"};
        static constexpr std::array<VoiceCare, 4> kReady{{{}, {0.6f, -2, 2, 1, 0.4f}, {0.9f, -4, 3, 0, 0.5f}, {0.5f, 3, 2, 3, 0.8f}}};
        const VoiceCare& care = clip().sound.care;
        const auto known = std::find(kReady.begin(), kReady.end(), care);
        p.chips(rect.cutTop(p.u(34)), kNames, known == kReady.end() ? -1 : static_cast<int>(known - kReady.begin()), chips_, [this](int i) {
            apply([&](Clip& c) { c.sound.care = kReady[static_cast<size_t>(i)]; });
        });
        rect.cutTop(p.u(8));
        Column rows(p, rect, scroll_, length_);
        tune(p, rows.row(), "Less noise", care.noise, {0, 1, 0}, percent(care.noise), [](Clip& c, Micros, float to) { c.sound.care.noise = to; });
        band(p, rows.row(), "Bass", &VoiceCare::bass);
        band(p, rows.row(), "Middle", &VoiceCare::middle);
        band(p, rows.row(), "Treble", &VoiceCare::treble);
        tune(p, rows.row(), "Compressor", care.even, {0, 1, 0}, percent(care.even), [](Clip& c, Micros, float to) { c.sound.care.even = to; });
    }

    // A voice is often cut into many clips.
    std::function<void()> forAll() override {
        const timeline::Track* track = session().project().trackOf(clip().id);
        if (track == nullptr || track->clips.size() < 2) return {};
        return [this] {
            session().change([&](timeline::Project& project) {
                const VoiceCare care = clip().sound.care;
                for (Clip& other : project.trackOf(clip().id)->clips) {
                    if (other.as<timeline::MediaContent>() != nullptr) other.sound.care = care;
                }
            });
            session().say("All clips of this layer sound like this now");
        };
    }

private:
    void band(Painter& p, const Rect& rect, std::string_view name, float VoiceCare::* part) const {
        const float value = clip().sound.care.*part;
        tune(p, rect, name, value, {-VoiceCare::kMostDecibels, VoiceCare::kMostDecibels, 0}, decibels(value), [part](Clip& c, Micros, float to) { c.sound.care.*part = to; });
    }

    Scroll chips_, scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr cleanVoice(Desk& desk) { return std::make_unique<CleanVoicePanel>(desk); }

}  // namespace kortavo::ui::panels
