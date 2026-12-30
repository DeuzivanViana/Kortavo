#pragma once

#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

#include "ui/painter.h"

namespace kortavo::ui {

// A number for who wants to know, with its name.
struct Fact {
    std::string_view name;
    std::string value;
};

inline constexpr float kFactHeight = 34;  // units, of a name with its value below

std::string sizeText(int64_t bytes);

// Two in each row. Takes what it needs from the top of `rect`.
void drawFacts(Painter& p, Rect& rect, std::span<const Fact> facts);

template <typename... Values>
std::string written(const char* format, Values... values) {
    char text[64];
    std::snprintf(text, sizeof text, format, values...);
    return text;
}

}  // namespace kortavo::ui
