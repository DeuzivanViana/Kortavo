# Home, themes, captions: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Marks that respect the column, a tool bar that remembers, one auto beat, the first page with its round button, 44 more themes, and caption marks to adjust.

**Architecture:** Each change stays in its layer. New ways to show the word being said go to the end of `Karaoke`; themes are data, one file for each family. Paths begin in `app/src/main/cpp`.

**Tech Stack:** C++20, nlohmann-json, the project's own test framework (`tests/check.h`).

**Spec:** `docs/superpowers/specs/2026-12-30-home-themes-captions-design.md`

## Global Constraints

- Texts on the screen are in English. A saved project looks as it did.
- Run: `ninja -C <build> kortavo_tests && <build>/.../kortavo_tests`; success is `0 failed checks`.
- Deuzivan asked for all stages in a row, straight to `main`, without a pull request.

## Review Focus

- A project saved before: marks of captions as before, canvas not "as the first video" (Tasks 2, 4).
- Fewer tools than the remembered place: the bar is clamped, not empty (Task 1).
- Back while the formats are open closes them, not the app (Task 2).
- A red theme: the text on its accent can be read (Task 3).
- Numbers out of range in a file: corners and sizes are clamped (Task 4).

### Task 1: Timeline, tool bar, auto beat

**Files:** `src/ui/{timeline_view,tool_bar,rhythm_panel,utility_panel}.cpp`, `src/studio/rhythm.{h,cpp}`, delete `src/studio/beats.{h,cpp}`; tests in `ui_test.cpp`, `studio_test.cpp`

- [x] Marks and guide are clipped at `rect.x + kNames`; a mark behind it takes no tap.
- [x] `ToolBar` keeps one `Scroll` for the project, one for choosing and one for each `TrackKind`.
- [x] `findRhythm(session, worker, ClipId only, done)`: with a clip, only that clip is heard. Times stay those of the project.
- [x] The clip tool is "Auto beat" and opens `panels::rhythm`. Clearing marks also empties `sound.beats` of every clip.

### Task 2: First page

**Files:** `src/ui/home_screen.{h,cpp}`, `src/ui/settings_view.{h,cpp}`, `src/timeline/project.h`, `src/storage/{project_json,preferences}.cpp`, `src/studio/importer.cpp`, `src/ui/project_panels.cpp`; tests in `ui_test.cpp`, `studio_test.cpp`, `storage_test.cpp`

- [x] `Canvas::asFirst` (bool, false) is saved; `place` shapes the project only when it is set, then clears it; so does the Format panel.
- [x] Bar with "Projects", the round button and "Settings". The button opens a card: "As the first video" and the 8 formats. A tap creates; `Preferences::formatOfFirst`, `ratioWidth`, `ratioHeight` keep the last choice.
- [x] Opening a file: icon at the top; a button "Open a project" while the list is empty.
- [x] "New projects" leaves the settings.

### Task 3: Themes

**Files:** create `src/ui/palette.h`, `src/ui/core_colors.h`, `src/ui/{own,core,black,ir,blood,abyss}_themes.h`; change `src/ui/theme.h`, `src/ui/settings_view.cpp`; test in `ui_test.cpp`

- [x] `ThemeFamily {label, std::span<const ThemeEntry>}`; `kThemeFamilies`; `theme::named` looks through all.
- [x] `coreTheme(CoreColors)` maps bg, bg_1, bg_3, line_nr, fg_3, fg_2, fg, teal, red as in the spec.
- [x] Every theme passes the readability test; ids are unique; 54 in all.

### Task 4: Captions

**Files:** `src/timeline/clip.h`, `src/storage/project_json.cpp`, `src/render/{catalog.h,spoken.cpp,spoken_looks.cpp,text_presets.cpp,frame_plan.h,frame_plan.cpp}`, `src/platform/text_artist.cpp`, `src/ui/text_panels.cpp`; tests in `render_test.cpp`, `storage_test.cpp`, `ui_test.cpp`

- [x] `TextStyle::markCorner`, `markSize`, `markLine` = -1 (as the way draws it), clamped when loaded.
- [x] `SpokenEntry` says which of the three a way has; the Words tab shows only those.
- [x] `Karaoke` gains `Slide, Impact, Glitch, Ripple, Typing, Flip, Heartbeat, RiseFall`.
- [x] One look for each way: 17 kept and 8 new; no two share a way. "Marker" goes. 8 more ready texts with entrances none uses yet.

### Task 5: See it, and publish

- [x] Build for the desktop, look at each changed screen, renew the pictures of the README that show them, push to `main`, and see the APK workflow pass.
