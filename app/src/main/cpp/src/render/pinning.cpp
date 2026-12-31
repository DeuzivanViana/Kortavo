#include "render/pinning.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/frame_plan.h"

namespace kortavo::render {
namespace {

using timeline::Spot;

constexpr double kCalmest = 0.4;    // seconds, of the bell curve
constexpr double kSteadyForm = 0.1;  // the same for size and turn, at least: they tremble more, and nobody misses it
constexpr double kReach = 2.5;

float degrees(float radians) { return radians * 180 / std::numbers::pi_v<float>; }

// The middle of what lies around; `take` adds a spot with a weight.
template <typename Take>
void around(const timeline::TargetPath& path, long at, double seconds, const Take& take) {
    const double width = seconds * static_cast<double>(kSecond) / static_cast<double>(path.step);
    const long last = static_cast<long>(path.spots.size()) - 1;
    // As far on both sides, or the ends of a movement would be pulled inwards.
    const long reach = std::min({static_cast<long>(width * kReach), at, last - at});
    double all = 0;
    const auto weightOf = [width](long i) { return width <= 0 ? 1.0 : std::exp(-static_cast<double>(i * i) / (2 * width * width)); };
    for (long i = -reach; i <= reach; i++) all += weightOf(i);
    for (long i = -reach; i <= reach; i++) take(path.spots[static_cast<size_t>(at + i)], static_cast<float>(weightOf(i) / all));
}

}  // namespace

Spot Ground::placed(const Spot& in) const {
    Spot spot = in;
    spot.x = x + in.x * xx + in.y * yx;
    spot.y = y + in.x * xy + in.y * yy;
    spot.size = in.size * size();
    const bool mirrored = xx * yy - xy * yx < 0;
    // Of a mirrored picture the step down is the one that tells how it is turned.
    spot.turn = mirrored ? degrees(std::atan2(-yx, yy)) - in.turn : degrees(std::atan2(xy, xx)) + in.turn;
    return spot;
}

timeline::Carry::Place Ground::inPicture(float toX, float toY) const {
    const float whole = xx * yy - xy * yx, dx = toX - x, dy = toY - y;
    if (std::fabs(whole) < 1e-9f) return {0, 0};
    return {(dx * yy - dy * yx) / whole, (dy * xx - dx * xy) / whole};
}

float Ground::size() const { return std::sqrt(std::fabs(xx * yy - xy * yx)); }

Ground groundOf(const Layer& video, float aspect) {
    const float zoom = std::max(video.hold.zoom, 1.0f), hold = zoom > 1 ? -video.hold.turn : 0.0f, holdX = zoom > 1 ? video.hold.x : 0, holdY = zoom > 1 ? video.hold.y : 0;
    const float seenWidth = std::max(1 - video.crop.left - video.crop.right, 0.01f), seenHeight = std::max(1 - video.crop.top - video.crop.bottom, 0.01f);
    // The steps of the shader in gl/shaders.cpp, back from the picture to the edges it is seen in, and on to the canvas.
    const auto edges = [&](float x, float y) {
        x -= holdX;
        y -= holdY;
        const float heldX = (x * std::cos(hold) - y * std::sin(hold)) * zoom, heldY = (x * std::sin(hold) + y * std::cos(hold)) * zoom;
        float acrossX = (heldX / std::max(aspect, 0.01f) + 0.5f - video.crop.left) / seenWidth - 0.5f, downY = (heldY + 0.5f - video.crop.top) / seenHeight - 0.5f;
        if (video.flipX) acrossX = -acrossX;
        if (video.flipY) downY = -downY;
        return video.slant.place(acrossX * video.width * video.scale * video.stretchX, downY * video.height * video.scale * video.stretchY);
    };
    const float angle = video.rotation * std::numbers::pi_v<float> / 180, c = std::cos(angle), s = std::sin(angle);
    const auto canvas = [&](float x, float y) {
        const auto [across, down] = edges(x, y);
        return std::pair{video.x + across * c - down * s, video.y + across * s + down * c};
    };
    const auto [x, y] = canvas(0, 0);
    const auto [rightX, rightY] = canvas(1, 0);
    const auto [downX, downY] = canvas(0, 1);
    return {x, y, rightX - x, rightY - y, downX - x, downY - y};
}

Spot spotAt(const timeline::TargetPath& path, Micros time, float calm) {
    if (path.spots.empty()) return {};
    const long at = static_cast<long>(std::clamp<Micros>((time - path.from) / path.step, 0, static_cast<Micros>(path.spots.size()) - 1));
    const double width = kCalmest * std::clamp(calm, 0.0f, 1.0f);
    Spot spot{0, 0, 0, 0, path.spots[static_cast<size_t>(at)].seen};
    around(path, at, width, [&spot](const Spot& near, float weight) {
        spot.x += near.x * weight;
        spot.y += near.y * weight;
    });
    around(path, at, std::max(width, kSteadyForm), [&spot](const Spot& near, float weight) {
        spot.size += near.size * weight;
        spot.turn += near.turn * weight;
    });
    return spot;
}

}  // namespace kortavo::render
