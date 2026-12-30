#include "ui/export_progress.h"

#include <array>
#include <cstdio>
#include <numeric>

#include "base/files.h"

namespace kortavo::ui {
namespace {

constexpr double kMeasure = 0.5;    // seconds between two looks at the speed
constexpr size_t kMeasures = 60;    // that the graph keeps
constexpr size_t kLately = 6;       // of them make the number
constexpr float kFact = 34;         // units, for a name with its value below

template <typename... Values>
std::string written(const char* format, Values... values) {
    char text[64];
    std::snprintf(text, sizeof text, format, values...);
    return text;
}

}  // namespace

void ExportProgress::measure(double seconds, int64_t frame) {
    if (started_ < 0) started_ = measured_ = seconds;
    if (seconds - measured_ < kMeasure) return;
    speeds_.push_back(static_cast<float>(static_cast<double>(frame - measuredFrame_) / (seconds - measured_)));
    if (speeds_.size() > kMeasures) speeds_.pop_front();
    measured_ = seconds;
    measuredFrame_ = frame;
    written_ = files::sizeOf(movie_.path);
}

void ExportProgress::draw(Painter& p, Rect rect, const engine::ExportWatch::State& state, float part, float share) {
    measure(p.seconds, state.frame);
    const bool copies = state.frames > 0 && state.frame >= state.frames && part >= share;
    const float drawn = state.frames == 0 ? 0 : static_cast<float>(state.frame) / static_cast<float>(state.frames);

    // The picture takes what the numbers leave.
    const float numbers = p.u(66 + 14 + 5 * kFact + 58);
    const float aspect = static_cast<float>(movie_.format.width) / static_cast<float>(movie_.format.height);
    const Rect place = rect.cutTop(std::max(rect.h - numbers, p.u(120)));
    const float height = std::min(place.h, place.w / aspect), width = height * aspect;
    const Rect frame{place.center().x - width / 2, place.center().y - height / 2, width, height};
    p.canvas.fractal(state.picture, frame, p.u(radius::medium), {.part = drawn, .seconds = static_cast<float>(p.seconds - started_), .tint = color::accent, .ground = color::surface});
    p.canvas.outline(frame, color::line, p.u(radius::medium), p.u(1));

    rect.cutTop(p.u(10));
    Rect line = rect.cutTop(p.u(30));
    p.label(line.cutLeft(p.u(90)), percent(part), Font::Title);
    p.label(line, copies ? "Copying it to the gallery" : state.frame == 0 ? "Opening the encoder" : drawn >= 1 ? "Closing the file" : "Drawing and encoding", Font::Body, color::muted, Side::Right);
    const Rect bar = rect.cutTop(p.u(6));
    p.canvas.fill(bar, color::line, bar.h / 2);
    p.canvas.fill({bar.x, bar.y, std::max(bar.w * part, bar.h), bar.h}, color::accent, bar.h / 2);
    rect.cutTop(p.u(14));

    const double spent = p.seconds - started_;
    const std::string left = part > 0.03f && spent > 2 ? clockText(fromSeconds(spent / part * (1 - part)) + kSecond) : "…";
    const size_t lately = std::min(speeds_.size(), kLately);
    const float speed = lately == 0 ? 0 : std::accumulate(speeds_.end() - static_cast<std::ptrdiff_t>(lately), speeds_.end(), 0.0f) / static_cast<float>(lately);
    const Micros at = state.frames == 0 ? 0 : static_cast<Micros>(static_cast<double>(movie_.duration) * drawn);
    struct Fact {
        std::string_view name;
        std::string value;
    };
    const std::array<Fact, 10> facts{{
        {"Frame", std::to_string(state.frame) + " / " + std::to_string(state.frames)},
        {"Time in the movie", preciseClockText(at) + " / " + preciseClockText(movie_.duration)},
        {"Elapsed", clockText(fromSeconds(spent))},
        {"Left", left},
        {"Speed", lately == 0 ? "…" : written("%.1f fps  ·  %.2fx", static_cast<double>(speed), static_cast<double>(speed) / movie_.format.framesPerSecond)},
        {"Written", written_ == 0 ? "…" : written("%.1f MB", static_cast<double>(written_) / 1e6)},
        {"Picture", written("%d x %d  ·  %d fps", movie_.format.width, movie_.format.height, movie_.format.framesPerSecond)},
        {movie_.format.codec == media::VideoCodec::Hevc ? "H.265 aims at" : "H.264 aims at", written("%.1f Mbit/s", movie_.format.videoBitRate / 1e6)},
        {"Encoder", movie_.encoder.empty() ? "Unknown" : movie_.encoder},
        {"Graphics chip", movie_.chip.empty() ? "Unknown" : movie_.chip},
    }};
    const float half = (rect.w - p.u(12)) / 2;
    for (size_t i = 0; i < facts.size(); i += 2) {
        Rect row = rect.cutTop(p.u(kFact));
        for (size_t side = 0; side < 2; side++) {
            Rect fact = side == 0 ? row.cutLeft(half) : row.cutRight(half);
            p.label(fact.cutTop(p.u(14)), facts[i + side].name, Font::Small, color::faint);
            p.label(fact.cutTop(p.u(17)), facts[i + side].value, Font::Body);
        }
    }
    drawSpeed(p, rect.cutTop(p.u(50)));
}

// Frames a second since it began, on a soft grid.
void ExportProgress::drawSpeed(Painter& p, const Rect& rect) const {
    p.canvas.fill(rect, color::surface, p.u(radius::small));
    const Rect box = rect.inset(p.u(8), p.u(6));
    for (const float level : {0.0f, 0.5f, 1.0f}) p.canvas.line({box.x, box.y + box.h * level}, {box.right(), box.y + box.h * level}, color::line.withAlpha(0.6f), p.u(0.8f));
    if (speeds_.size() < 2) return;
    const float most = std::max(*std::max_element(speeds_.begin(), speeds_.end()), 1.0f), step = box.w / static_cast<float>(kMeasures - 1);
    const auto placeOf = [&](size_t i) { return Point{box.x + step * static_cast<float>(i), box.bottom() - speeds_[i] / most * box.h}; };
    for (size_t i = 1; i < speeds_.size(); i++) p.canvas.line(placeOf(i - 1), placeOf(i), color::accent, p.u(1.6f));
    p.label({box.x, box.y, box.w, p.u(14)}, written("max %.0f fps", static_cast<double>(most)), Font::Small, color::faint, Side::Right);
}

}  // namespace kortavo::ui
