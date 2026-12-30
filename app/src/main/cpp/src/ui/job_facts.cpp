#include "ui/job_facts.h"

#include <algorithm>
#include <array>

#include "base/time.h"

namespace kortavo::ui {
namespace {

using Unit = Progress::Unit;

constexpr float kStage = 22;                                   // units
constexpr double kLookEvery = 0.25, kLately = 3, kSoon = 0.7;  // seconds: between looks, that make the speed, before it means something
constexpr float kLeast = 0.03f;                                // of the work, before the time that is left can be told
const std::string kUnknown = "\u2026";

std::string amount(int64_t count, Unit unit) {
    switch (unit) {
        case Unit::Bytes: return sizeText(count);
        case Unit::Micros: return clockText(count);
        case Unit::Frames: return std::to_string(count);
        case Unit::None: break;
    }
    return kUnknown;
}

std::string doneText(const Progress::Stage& stage) {
    if (stage.unit == Unit::None) return kUnknown;
    return stage.total > 0 ? amount(stage.done, stage.unit) + " / " + amount(stage.total, stage.unit) : amount(stage.done, stage.unit);
}

std::string speedText(double speed, Unit unit) {
    if (speed <= 0) return kUnknown;
    switch (unit) {
        case Unit::Bytes: return sizeText(static_cast<int64_t>(speed)) + "/s";
        case Unit::Micros: return written("%.1fx real time", speed / static_cast<double>(kSecond));
        case Unit::Frames: return written("%.1f fps", speed);
        case Unit::None: break;
    }
    return kUnknown;
}

std::string_view doneName(Unit unit) {
    switch (unit) {
        case Unit::Micros: return "Heard";
        case Unit::Frames: return "Frame";
        default: return "Done";
    }
}

}  // namespace

float JobFacts::height(const Painter& p) const { return p.u(kStage + 2 * kFactHeight); }

double JobFacts::speedOf(const Progress::Stage& stage, double seconds) {
    if (stage.number != stage_ || (!looks_.empty() && stage.done < looks_.back().done)) looks_.clear();
    stage_ = stage.number;
    if (looks_.empty() || seconds - looks_.back().seconds >= kLookEvery) looks_.push_back({seconds, stage.done});
    while (looks_.size() > 2 && seconds - looks_.front().seconds > kLately) looks_.pop_front();
    const double spent = looks_.back().seconds - looks_.front().seconds;
    return spent < kSoon ? 0 : static_cast<double>(looks_.back().done - looks_.front().done) / spent;
}

void JobFacts::draw(Painter& p, Rect rect) {
    if (started_ < 0) started_ = p.seconds;
    const Progress::Stage stage = progress_.stage();
    const float part = progress_.fraction();
    const double spent = p.seconds - started_, speed = speedOf(stage, p.seconds);
    p.label(rect.cutTop(p.u(kStage)), stage.name.empty() ? "Working" : stage.name, Font::Small, color::muted);
    const auto clipped = p.clip(rect);
    const std::array<Fact, 4> facts{{
        {doneName(stage.unit), doneText(stage)},
        {"Speed", speedText(speed, stage.unit)},
        {"Elapsed", clockText(fromSeconds(spent))},
        {"Left", part > kLeast && spent > kSoon ? clockText(fromSeconds(spent / part * (1 - part)) + kSecond) : kUnknown},
    }};
    drawFacts(p, rect, facts);
}

}  // namespace kortavo::ui
