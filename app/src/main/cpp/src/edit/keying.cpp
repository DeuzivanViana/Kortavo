#include "edit/keying.h"

#include <utility>

#include "base/hsv.h"

namespace kortavo::edit {
namespace {

constexpr float kGrey = 0.15f;                   // less saturation than this is no color
constexpr float kFirstCold = 65, kLastCold = 275;  // hues that skin does not have

bool isGrey(Color color) {
    const Hsv hsv = Hsv::from(color);
    return hsv.saturation * hsv.value < kGrey;
}

void start(timeline::Animated& number, float value) {
    if (!number.isAnimated()) number = value;
}

}  // namespace

size_t keyColorCount(const Key& key) { return key.more.size() + 1; }

Color keyColor(const Key& key, size_t place) { return place == 0 || place > key.more.size() ? key.color : key.more[place - 1]; }

void setKeyColor(Key& key, size_t place, Color color) {
    color = color.withAlpha(1);
    if (place > 0) {
        if (place <= key.more.size()) key.more[place - 1] = color;
        else if (keyColorCount(key) < timeline::kMostKeyColors) key.more.push_back(color);
        return;
    }
    const bool wasGrey = isGrey(key.color), grey = isGrey(color);
    const float hue = Hsv::from(color).hue;
    key.color = color;
    if (grey != wasGrey) {
        setKeyMethod(key, grey ? timeline::KeyMethod::Exact : timeline::KeyMethod::Screen);
        start(key.light, grey ? 1.0f : 0.0f);
    }
    start(key.spill, !grey && hue > kFirstCold && hue < kLastCold ? 1.0f : 0.0f);
}

void removeKeyColor(Key& key, size_t place) {
    if (key.more.empty() || place > key.more.size()) return;
    if (place == 0) key.color = key.more.front();
    key.more.erase(key.more.begin() + static_cast<std::ptrdiff_t>(place == 0 ? 0 : place - 1));
}

void setKeyMethod(Key& key, timeline::KeyMethod method) {
    if (std::exchange(key.method, method) == method) return;
    const bool exact = method == timeline::KeyMethod::Exact;
    start(key.reach, exact ? 0.08f : 0.45f);
    start(key.softness, exact ? 0.06f : 0.3f);
}

}  // namespace kortavo::edit
