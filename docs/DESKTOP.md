# Kortavo on a computer

![The editor in a wide window](screenshots/desktop.jpg)

The computer build is the same program with the same features. What differs is how it is used, and all of it depends on
`Viewport::hasMouse`, which only `platform/sdl_window.cpp` sets. OpenGL ES 3 stays: Mesa and the drivers of Linux offer it.

## The window

- **Library**, at the left: a rail with Media, Overlay, Audio, Text, Captions, Effects, Transitions, Filters, Shapes and More.
- **Player**, in the middle: the movie, its time, the buttons to play, the format and the whole screen.
- **Properties**, at the right: what is selected, in *Basic*, *Look*, *Motion* and *Sound*. With nothing selected, the project.
- **Timeline**, below, as wide as the window. It stands still and the playhead moves over it. At the left of each track are its
  name, its lock and its eye. Above it are the tools to edit, the magnet, the link and the zoom.
- The *Menu* at the top has what concerns the whole project. *Shortcuts* and *Export* are at the right.
- The lines between the parts can be pulled.
- The start page has its pages at the left and the projects beside them.
- A narrow window looks as on a phone. **F11** fills the screen.

## Keys

**F1** shows this list in the program, and so does *Shortcuts* at the top.

| Key | What it does |
| --- | --- |
| Space | Play and pause |
| X, Ctrl B | Split the selected clip at the playhead; with nothing selected, the clip of the main track |
| Q, W | Cut away what is before or after the playhead |
| G | Move the selected clip back until it touches the one before it on its track |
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
| Wheel | Through the timeline, or through a list. While the movie plays, the timeline stays where you scrolled it |
| Shift wheel | Through the tracks |
| Ctrl wheel | More or less time over the timeline; the selected layer larger or smaller over the movie |
| Drag a clip | Moves it at once, without holding it first |
| Drag beside the clips | Chooses all clips the frame touches |
| Ctrl click | Chooses one more clip, or leaves it out |
| Right click a clip | What can be done to it |
| Drag from the library | Puts a video, photo or background where it is let go: into the main track, or over it |
| Click or drag the ruler | Goes there |
| Drag the bar below | Moves the timeline |
| Drop files on the window | Into the open project, or into a new one from the start page |

## What makes it easier, and where it is

| What | Where |
| --- | --- |
| Where each part stands, lines that can be pulled, menu | `ui/editor_desk.cpp` |
| Library and properties | `ui/library.cpp`, `ui/library_panels.cpp`, `ui/inspector.cpp` |
| Timeline that stands still, names of tracks, frame to choose clips | `ui/timeline_mouse.cpp` |
| Start page | `ui/home_screen.cpp`, `drawAtDesk` |
| Keys and their list, from one table | `ui/shortcuts.cpp`, `ui/shortcut_panel.cpp` |
| Split and trim without selecting first | `ui/editor_screen.cpp`, `clipHere` |
| Buttons that light up under the pointer, names of buttons with only an icon | `ui/painter.cpp`, `answer` and `hint`; `ui/app.cpp`, `drawHint` |
| Wheel, clicks on the ruler, clips that move at once | `ui/timeline_view.cpp`, `ui/touch_map.cpp` |
| Dropped files | `platform/sdl_window.cpp`, `takeDropped`; `ui/app.cpp`, `onDrop` |

## Safety

- The model for captions is downloaded without a shell, only over HTTPS, and the download can be cancelled.
- Dropped folders and files that are not there any more are left out. What is dropped goes the same way as chosen files: it is
  copied into the project and looked at before it is used.
- A key that is held repeats only what is meant to repeat, such as going on by a picture. Splitting does not.
