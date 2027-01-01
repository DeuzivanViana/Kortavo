#pragma once

#include <cstdint>
#include <optional>

#include "ui/geometry.h"

namespace kortavo::ui {

enum class Key { Back, Enter, Backspace, Delete, Left, Right, Home, End, Space, Undo, Redo, Split,
    // Only on a computer: shortcuts.cpp says what they do.
    FarLeft, FarRight, PreviousCut, NextCut, TrimStart, TrimEnd, CloseGap, Mark, Keyframe, Text, Lock, Duplicate, ChooseAll, Group, Import, Export, Save, ZoomIn, ZoomOut, Watch,
    Help, Paste
};

enum class PointerAction { Down, Move, Up, Cancel };

// What points: the mouse, or one of the fingers on the screen, by the number the window gave it.
enum class Pointer : uint64_t { Mouse };

// Two fingers since the last call: where their middle went, how much further apart they are and how far they turned.
struct Pinch {
    Point from, to;
    float scale = 1, turn = 0;  // degrees, clockwise
};

// The wheel of a mouse, or two fingers on a pad: how many notches it went to the right and down.
struct Wheel {
    float across = 0, down = 0;
    bool shift = false;
};

// The screen: its size in pixels, the part without status bar, camera cutouts and keyboard, and how many pixels a
// layout unit has. Phones are 360 units wide.
struct Viewport {
    Rect screen, safe;
    float unit = 1;
    bool hasMouse = false;         // a computer: there is room for more, and a pointer that is somewhere without touching
    std::optional<Point> pointer;  // where that is
    bool addsToChoice = false;     // the key for that is held: a click takes one more clip
};

}  // namespace kortavo::ui
