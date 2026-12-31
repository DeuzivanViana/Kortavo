#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include "base/color.h"

namespace kortavo {

// A color as people look for one: which, how strong and how bright.
struct Hsv {
    float hue = 0;                    // degrees, from 0 to 360
    float saturation = 0, value = 0;  // 0 to 1

    static Hsv from(Color c) {
        const float r = c.r, g = c.g, b = c.b, most = std::max({r, g, b}), range = most - std::min({r, g, b});
        if (range == 0) return {0, 0, most / 255};
        const float sixth = most == r ? (g - b) / range : most == g ? 2 + (b - r) / range : 4 + (r - g) / range;
        return {sixth < 0 ? sixth * 60 + 360 : sixth * 60, range / most, most / 255};
    }
    Color color() const {
        const auto channel = [this](float shift) {
            const float k = std::fmod(shift + hue / 60, 6.0f);
            return static_cast<uint8_t>(std::lround(255 * value * (1 - saturation * std::clamp(std::min(k, 4 - k), 0.0f, 1.0f))));
        };
        return {channel(5), channel(3), channel(1)};
    }
};

// "#1A2B3C", and the other way with or without the sign, also in three digits. Transparency is no part of it.
inline std::string hexOf(Color c) {
    char text[8];
    std::snprintf(text, sizeof text, "#%02X%02X%02X", static_cast<unsigned>(c.r), static_cast<unsigned>(c.g), static_cast<unsigned>(c.b));
    return text;
}

inline std::optional<Color> colorFromHex(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '#')) text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
    if (text.size() != 3 && text.size() != 6) return std::nullopt;
    uint32_t rgb = 0;
    for (const char c : text) {
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return std::nullopt;
        rgb = rgb << 4 | static_cast<uint32_t>(digit);
        if (text.size() == 3) rgb = rgb << 4 | static_cast<uint32_t>(digit);
    }
    return Color::fromHex(rgb);
}

}  // namespace kortavo
