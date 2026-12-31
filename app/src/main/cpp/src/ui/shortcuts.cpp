#include "ui/shortcuts.h"

#include <algorithm>

namespace kortavo::ui {
namespace {

constexpr Shortcut kShortcuts[] = {
    {Key::Space, 0, false, false, "Space", "Play and pause"},
    {Key::Split, 'x', false, false, "X", "Split at the playhead"},
    {Key::Split, 'b', true, false, "", ""},
    {Key::TrimStart, 'q', false, false, "Q", "Cut away what is before the playhead"},
    {Key::TrimEnd, 'w', false, false, "W", "Cut away what is after the playhead"},
    {Key::CloseGap, 'g', false, false, "G", "Move back to the clip before"},
    {Key::Delete, 0, false, false, "Delete", "Delete what is selected"},
    {Key::Duplicate, 'd', true, false, "Ctrl D", "Duplicate"},
    {Key::Undo, 'z', true, false, "Ctrl Z", "Undo"},
    {Key::Redo, 'z', true, true, "Ctrl Shift Z", "Redo"},
    {Key::Redo, 'y', true, false, "", ""},
    {Key::Left, 0, false, false, "\u2190  \u2192", "One picture back or on"},
    {Key::FarLeft, 0, false, true, "Shift \u2190  \u2192", "One second back or on"},
    {Key::PreviousCut, 0, false, false, "\u2191  \u2193", "To the cut before or after"},
    {Key::Home, 0, false, false, "Home  End", "To the beginning or the end"},
    {Key::Mark, 'm', false, false, "M", "Mark this moment"},
    {Key::Keyframe, 'k', false, false, "K", "Keyframe here, or take it away"},
    {Key::Text, 't', false, false, "T", "Add a text"},
    {Key::Lock, 'l', false, false, "L", "Lock or unlock"},
    {Key::ChooseAll, 'a', true, false, "Ctrl A", "Choose all clips"},
    {Key::Group, 'g', true, false, "Ctrl G", "Group the chosen clips"},
    {Key::Import, 'i', true, false, "Ctrl I", "Add videos and photos"},
    {Key::Export, 'e', true, false, "Ctrl E", "Export"},
    {Key::Save, 's', true, false, "Ctrl S", "Save now"},
    {Key::ZoomIn, '+', false, false, "+  \u2212", "More or less time on the screen"},
    {Key::ZoomIn, '=', false, false, "", ""},
    {Key::ZoomOut, '-', false, false, "", ""},
    {Key::Watch, 'f', false, false, "F", "Only the movie"},
    {Key::Help, '?', false, false, "F1", "This list"},
    {Key::Paste, 'v', true, false, "Ctrl V", "Paste, while a text is typed"},
    {Key::Back, 0, false, false, "Esc", "Close, or select nothing"},
};

bool isLetter(char sign) { return sign >= 'a' && sign <= 'z'; }

}  // namespace

std::span<const Shortcut> shortcuts() { return kShortcuts; }

std::optional<Key> shortcutOf(char letter, bool control, bool shift) {
    const auto found = std::find_if(std::begin(kShortcuts), std::end(kShortcuts), [&](const Shortcut& s) {
        return letter != 0 && s.letter == letter && s.control == control && (s.shift == shift || !isLetter(letter));
    });
    return found == std::end(kShortcuts) ? std::nullopt : std::optional(found->key);
}

bool repeats(Key key) {
    constexpr Key kRepeating[] = {Key::Left, Key::Right, Key::FarLeft, Key::FarRight, Key::PreviousCut, Key::NextCut, Key::Backspace, Key::Delete, Key::Undo, Key::Redo, Key::ZoomIn, Key::ZoomOut};
    return std::find(std::begin(kRepeating), std::end(kRepeating), key) != std::end(kRepeating);
}

}  // namespace kortavo::ui
