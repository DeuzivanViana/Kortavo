#include "edit/camera_moves.h"

#include <cmath>
#include <initializer_list>
#include <numbers>

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::CameraContent;

struct Stop {
    double part;  // of the time
    float value;
};

void go(Animated& number, Micros duration, std::initializer_list<Stop> stops, std::string_view easing = "smooth") {
    number = Animated(stops.begin()->value);
    for (const Stop& stop : stops) number.addKey({static_cast<Micros>(static_cast<double>(duration) * stop.part), stop.value, timeline::easingNamed(easing)});
}

// Small steps that never quite repeat, as of a hand.
void tremble(Animated& number, Micros duration, float reach, double faster) {
    constexpr float kSteps[] = {0, 0.7f, -0.4f, 0.9f, -0.8f, 0.2f, -1, 0.5f};
    constexpr Micros kStep = kSecond * 45 / 100;
    number = Animated(0);
    size_t i = 0;
    for (Micros at = 0; at < duration; at += static_cast<Micros>(static_cast<double>(kStep) / faster)) number.addKey({at, kSteps[i++ % std::size(kSteps)] * reach, timeline::easingNamed("smooth")});
}

constexpr CameraMove kMoves[] = {
    {"Push in", [](CameraContent& c, Micros time) { go(c.z, time, {{0, 0}, {1, 0.6f}}); }},
    {"Pull back", [](CameraContent& c, Micros time) { go(c.z, time, {{0, 0.6f}, {1, 0}}); }},
    {"Swing", [](CameraContent& c, Micros time) { go(c.orbitY, time, {{0, -30}, {1, 30}}); }},
    {"All around", [](CameraContent& c, Micros time) { go(c.orbitY, time, {{0, -180}, {1, 180}}, "linear"); }},
    {"Fly through", [](CameraContent& c, Micros time) { go(c.z, time, {{0, -2}, {1, 4}}, "linear"); }},
    {"Crane", [](CameraContent& c, Micros time) {
         go(c.orbitX, time, {{0, 45}, {1, 0}});
         go(c.z, time, {{0, -0.8f}, {1, 0}});
     }},
    // It goes away as fast as the lens comes near, so only the depth changes.
    {"Vertigo", [](CameraContent& c, Micros time) {
         constexpr float kEye = 1.5f, kFar = 3;
         c.z = Animated(0);
         c.lens = Animated(1);
         constexpr int kSteps = 6;
         for (int i = 0; i <= kSteps; i++) {
             const float back = kFar * static_cast<float>(i) / kSteps;
             c.z.addKey({time * i / kSteps, -back, timeline::easingNamed("linear")});
             c.lens.addKey({time * i / kSteps, (kEye + back) / kEye, timeline::easingNamed("linear")});
         }
     }},
    {"Slide aside", [](CameraContent& c, Micros time) { go(c.x, time, {{0, -0.6f}, {1, 0.6f}}); }},
    {"Rise", [](CameraContent& c, Micros time) { go(c.y, time, {{0, 0.7f}, {1, 0}}); }},
    {"Look around", [](CameraContent& c, Micros time) { go(c.lookY, time, {{0, -35}, {0.5, 35}, {1, 0}}); }},
    {"Whip", [](CameraContent& c, Micros time) { go(c.lookY, time, {{0, -90}, {0.25, 0}}, "snap"); }},
    {"Spiral", [](CameraContent& c, Micros time) {
         go(c.orbitY, time, {{0, -180}, {1, 0}});
         go(c.orbitX, time, {{0, 50}, {1, 0}});
         go(c.z, time, {{0, -2}, {1, 0}});
     }},
    // On a straight way past the middle, always looking at it.
    {"Fly past", [](CameraContent& c, Micros time) {
         constexpr float kEye = 1.5f, kAside = 1.4f;
         constexpr int kSteps = 8;
         c.x = Animated(-kAside);
         c.lookY = Animated(0);
         for (int i = 0; i <= kSteps; i++) {
             const float x = kAside * (2 * static_cast<float>(i) / kSteps - 1);
             c.x.addKey({time * i / kSteps, x, timeline::easingNamed("linear")});
             c.lookY.addKey({time * i / kSteps, std::atan2(-x, kEye) * 180 / std::numbers::pi_v<float>, timeline::easingNamed("linear")});
         }
     }},
    {"In the hand", [](CameraContent& c, Micros time) {
         tremble(c.orbitX, time, 1.2f, 1);
         tremble(c.orbitY, time, 1.6f, 0.8);
         tremble(c.roll, time, 0.7f, 0.6);
     }},
};

}  // namespace

std::span<const CameraMove> cameraMoves() { return kMoves; }

}  // namespace kortavo::edit
