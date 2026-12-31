# Kortavo on a computer

![The editor in a wide window](screenshots/desktop.jpg)

The computer build is the same program with the same features. What differs is how it is used, and all of it depends on
`Viewport::hasMouse`, which only `platform/sdl_window.cpp` sets. OpenGL ES 3 stays: Mesa and the drivers of Linux offer it.

## The window

- It opens wide, never larger than the screen. **F11** fills the screen.
- When it is wide, a panel opens beside the movie, and the timeline and the tools stay where they are.
- When it is narrow, it looks as on a phone.
- The line above the timeline can be pulled up and down.

## Keys

**F1** shows this list in the program, and so does *Shortcuts* in *Utilities*.

| Key | What it does |
| --- | --- |
| Space | Play and pause |
| X, Ctrl B | Split the selected clip at the playhead; with nothing selected, the clip of the main track |
| Q, W | Cut away what is before or after the playhead |
| Delete | Delete what is selected |
| Ctrl D | Duplicate |
| Ctrl Z, Ctrl Shift Z, Ctrl Y | Undo, redo |
| ← → | One picture back or on; with Shift, one second |
| ↑ ↓ | To the cut before or after |
| Home, End | To the beginning or the end |
| M | Mark this moment, or take the mark away |
| K | Keyframe here, or take it away |
| T | Add a text |
| L | Lock or unlock |
| Ctrl A, Ctrl G | Choose all clips, group the chosen ones |
| Ctrl I, Ctrl E, Ctrl S | Add videos and photos, export, save now |
| + − | More or less time on the timeline |
| F | Only the movie |
| Ctrl V | Paste, while a text is typed |
| Esc | Close, or select nothing. It never leaves the project |

While a text is typed, letters are only letters, and Delete never reaches the clip.

## Mouse

| | |
| --- | --- |
| Wheel | Through the movie over the timeline, through a list over a list |
| Shift wheel | Through the tracks |
| Ctrl wheel | More or less time over the timeline; the selected layer larger or smaller over the movie |
| Drag a clip | Moves it at once, without holding it first |
| Click the ruler | Goes there |
| Drop files on the window | Into the open project, or into a new one from the start page |

## What makes it easier, and where it is

| What | Where |
| --- | --- |
| Panel beside the movie, timeline that can be pulled larger | `ui/editor_screen.cpp`, `drawAtDesk` |
| Keys and their list, from one table | `ui/shortcuts.cpp`, `ui/shortcut_panel.cpp` |
| Split and trim without selecting first | `ui/editor_screen.cpp`, `clipHere` |
| Buttons that light up under the pointer, names of buttons with only an icon | `ui/painter.cpp`, `answer` and `hint`; `ui/app.cpp`, `drawHint` |
| Wheel, clicks on the ruler, clips that move at once | `ui/timeline_view.cpp`, `ui/touch_map.cpp` |
| Dropped files | `platform/sdl_window.cpp`, `takeDropped`; `ui/app.cpp`, `onDrop` |
| Settings and the last project no wider than is good to read | `ui/home_screen.cpp`, `ui/editor_screen.cpp` |

## Safety

- The model for captions is downloaded without a shell, only over HTTPS, and the download can be cancelled.
- Dropped folders and files that are not there any more are left out. What is dropped goes the same way as chosen files: it is
  copied into the project and looked at before it is used.
- A key that is held repeats only what is meant to repeat, such as going on by a picture. Splitting does not.
