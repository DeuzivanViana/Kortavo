#include "ui/transcription_progress.h"

#include <algorithm>

#include "captions/languages.h"

namespace kortavo::ui {
namespace {

using Watch = captions::TranscriptionWatch;

constexpr float kStage = 22, kSound = 46, kText = 92, kGap = 10;  // units
constexpr size_t kPhrases = 2;                                    // above the one that is being written
constexpr double kSoon = 2;                                       // seconds before a speed means something
const std::string kUnknown = "\u2026";

bool isHearing(const Watch::State& state) { return state.stage == Watch::Stage::Encoding || state.stage == Watch::Stage::Decoding; }

std::string_view stageName(const Watch::State& state, bool writesText) {
    switch (state.stage) {
        case Watch::Stage::Sound: return "Taking the sound from the videos";
        case Watch::Stage::Model: return writesText ? "Opening the speech model" : "Looking for speech";
        case Watch::Stage::Language: return "Finding out the language";
        case Watch::Stage::Encoding: return "Encoding the sound";
        case Watch::Stage::Decoding: return state.pass > 0 ? "Translating to English" : "Writing what is said";
    }
    return "";
}

// Each part of the sound as a line, in the accent color as far as it was heard.
void drawSound(Painter& p, const Rect& rect, const Watch::State& state) {
    p.canvas.fill(rect, color::background, p.u(radius::small));
    Rect box = rect.inset(p.u(8), p.u(6));
    if (!state.levels || state.levels->empty()) return;
    const std::vector<float>& levels = *state.levels;
    const float step = box.w / static_cast<float>(levels.size()), width = std::max(step * 0.6f, 1.0f);
    const float heard = state.duration == 0 ? 0 : static_cast<float>(static_cast<double>(state.heard) / static_cast<double>(state.duration));
    for (size_t i = 0; i < levels.size(); i++) {
        const float height = std::max(levels[i] * box.h, p.u(2)), x = box.x + step * static_cast<float>(i);
        const bool done = (static_cast<float>(i) + 0.5f) / static_cast<float>(levels.size()) <= heard;
        p.canvas.fill({x, box.center().y - height / 2, width, height}, done ? color::accent : color::line, width / 2);
    }
    if (heard > 0 && heard < 1) p.canvas.line({box.x + box.w * heard, box.y}, {box.x + box.w * heard, box.bottom()}, color::text, p.u(1.2f));
}

// The end of the text, as much as fits.
std::string_view endOf(Painter& p, const Rect& rect, std::string_view text) {
    while (p.paragraph(rect, text, Font::Body, color::text, false) > rect.h) {
        const size_t space = text.find(' ');
        if (space == std::string_view::npos) break;
        text.remove_prefix(space + 1);
    }
    return text;
}

void drawText(Painter& p, const Rect& rect, const Watch::State& state) {
    p.canvas.fill(rect, color::background, p.u(radius::small));
    Rect box = rect.inset(p.u(8), p.u(6));
    const auto clipped = p.clip(box);
    if (state.lines.empty() && state.draft.empty()) return p.label(box, "The text appears here as it is written", Font::Small, color::faint, Side::Center);
    for (size_t i = state.lines.size() - std::min(state.lines.size(), kPhrases); i < state.lines.size(); i++) {
        Rect row = box.cutTop(p.u(18));
        p.label(row.cutLeft(p.u(40)), clockText(state.lines[i].at), Font::Small, color::faint);
        p.label(row, state.lines[i].text, Font::Small, color::muted);
    }
    box.cutTop(p.u(4));
    p.paragraph(box, endOf(p, box, state.draft), Font::Body, color::text);
}

}  // namespace

float TranscriptionProgress::height(const Painter& p) const {
    return p.u(kStage + kSound + kGap + (writesText_ ? kText + kGap : 0) + static_cast<float>(factRows()) * kFactHeight);
}

void TranscriptionProgress::draw(Painter& p, Rect rect) {
    const Watch::State state = watch_->state();
    Rect line = rect.cutTop(p.u(kStage));
    if (state.duration > 0) p.label(line.cutRight(p.u(92)), clockText(state.heard) + " / " + clockText(state.duration), Font::Small, color::muted, Side::Right);
    p.label(line, stageName(state, writesText_), Font::Small, color::muted);

    // On a low screen the numbers stay and the pictures go.
    const auto fits = [&](float units) { return rect.h >= p.u(units + kGap + static_cast<float>(factRows()) * kFactHeight) - 1; };
    if (fits(kSound)) {
        drawSound(p, rect.cutTop(p.u(kSound)), state);
        rect.cutTop(p.u(kGap));
    }
    if (writesText_ && fits(kText)) {
        drawText(p, rect.cutTop(p.u(kText)), state);
        rect.cutTop(p.u(kGap));
    }
    const auto clipped = p.clip(rect);
    drawFacts(p, rect, factsOf(state, p.seconds));
}

std::vector<Fact> TranscriptionProgress::factsOf(const Watch::State& state, double seconds) {
    if (started_ < 0) started_ = seconds;
    if (isHearing(state) && pass_ != state.pass) {
        pass_ = state.pass;
        passStarted_ = seconds;
    }
    const double spent = seconds - started_, hearing = pass_ < 0 ? 0 : seconds - passStarted_;
    const double speed = hearing < kSoon || state.phrases == 0 ? 0 : toSeconds(state.heard) / hearing;  // seconds of sound in each second; a first try says little
    const Micros toHear = state.duration - state.heard + (state.passes - state.pass - 1) * state.duration;

    std::vector<Fact> facts{{"Elapsed", clockText(fromSeconds(spent))}};
    if (!writesText_) {
        facts.push_back({"Phrases", std::to_string(state.phrases)});
        facts.push_back({"Sound", "16 kHz, mono"});
        return facts;
    }
    std::string language = state.language.empty() ? kUnknown : std::string(captions::languageName(state.language));
    if (state.languageSureness > 0) {
        language = language.substr(0, language.find(" ("));  // no room for the country
        language += "  \u00B7  " + percent(state.languageSureness);
    }
    facts.push_back({"Left", speed > 0 ? clockText(fromSeconds(toSeconds(toHear) / speed) + kSecond) : kUnknown});
    facts.push_back({"Speed", speed > 0 ? written("%.1fx real time", speed) : kUnknown});
    facts.push_back({"Tokens", state.tokens == 0 ? kUnknown : hearing < kSoon ? std::to_string(state.tokens) : written("%d  \u00B7  %.1f/s", state.tokens, state.tokens / (hearing + 1e-3))});
    facts.push_back({"Language", std::move(language)});
    facts.push_back({"Confidence", state.sureness > 0 ? percent(state.sureness) : kUnknown});
    facts.push_back({"Written", written("%d phrases  \u00B7  %d words", state.phrases, state.words)});
    facts.push_back({"Pass", pass_ < 0 ? kUnknown : state.passes > 1 ? written("%d of %d", state.pass + 1, state.passes) : "Only one"});
    facts.push_back({"Model", state.model.empty() ? kUnknown : state.model});
    facts.push_back({"Processor", state.threads == 0 ? kUnknown : written("CPU, %d threads", state.threads)});
    return facts;
}

}  // namespace kortavo::ui
