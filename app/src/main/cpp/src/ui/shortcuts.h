#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "ui/input.h"

namespace kortavo::ui {

// The keys of a computer. One table for what they do and for the list the user reads.
struct Shortcut {
    Key key;
    char letter;  // 0: a key without a letter, which the window knows by itself
    bool control, shift;
    std::string_view keys, what;  // for the list; empty: another way to the same
};
std::span<const Shortcut> shortcuts();

// The key that a letter or a sign stands for, small and as it is without Shift. Signs do not care about Shift.
std::optional<Key> shortcutOf(char letter, bool control, bool shift);
// Whether a key that is held does it again and again.
bool repeats(Key key);

}  // namespace kortavo::ui
