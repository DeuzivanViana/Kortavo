# Security and fixes: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Honest progress, effects that open in their list, a playhead that stops, and projects that are safe to open.

**Architecture:** Each fault is mended in the layer where it begins; no layer gets a new dependency. Paths below begin in `app/src/main/cpp`.

**Tech Stack:** C++20, nlohmann-json, the project's own test framework (`tests/check.h`).

**Spec:** `docs/superpowers/specs/2026-12-30-fixes-and-security-design.md`

## Global Constraints

- Errors are values (`Status`); nothing throws out of `storage/`.
- Texts on the screen are in English, as the others are.
- Run: `cmake --build <build> --target kortavo_tests && <build>/kortavo_tests`; success is `0 failed checks`.

## Review Focus

- A project whose fields have the wrong type: refused or repaired, no exception (Task 4).
- A project name with `/` or of 300 letters: exports and pictures still get a file (Task 4).
- An import that is cancelled within a file: nothing is left, and no error is shown (Task 1).
- A clip with one effect: opens in the list as well (Task 2).
- A gentle throw of the timeline: still glides a little (Task 3).

### Task 1: Progress

**Files:** `src/audio/analysis.{h,cpp}`, `src/studio/{beats,leveling,importer,silence}.cpp`, `src/ui/export_screen.cpp`; tests in `audio_test.cpp`, `studio_test.cpp`, `ui_test.cpp`

- [x] `loudnessOf(reader, from, to, Progress&)` and `beatsOf(reader, Micros length, Progress&, closest)` report up to 1.
- [x] The export is 0 to 0.95 of its job and the gallery the rest. An import gives each file an equal part. Finding speech after listening goes on from 0.8.

### Task 2: Messages and effects

**Files:** `src/ui/app.cpp`, `src/ui/effect_panel.cpp`; test in `ui_test.cpp`

- [x] `App::say("")` shows nothing. `EffectPanel` begins with `Page::Stack` when there is an effect, and goes back to it, scrolled to the end, after one is added.

### Task 3: Playhead

**Files:** create `src/ui/throw.h`, change `src/ui/timeline_view.{h,cpp}`; test in `ui_test.cpp`

- [x] `float slowed(float speed, float elapsed)` in units a second: drag of 4 a second and brakes of 1900 units a second², worked out exactly so the frame rate does not matter. 3000 units a second stop within 0.6 s.

### Task 4: Safe projects

**Files:** `src/base/files.{h,cpp}`, `src/storage/{project_json,project_store}.cpp`, `src/studio/{cover,captioning,importer}.cpp`, `src/ui/export_screen.cpp`, `app/src/main/AndroidManifest.xml`; tests in `storage_test.cpp`, `studio_test.cpp`

- [x] `files::safeName(name, fallback)`: a file name without folders, reserved characters or more than 120 bytes, with its extension kept.
- [x] `ProjectStore::load` turns a path that leads out of the project into the file of that name in its `media` folder.
- [x] Numbers of a wrong type or out of range never throw or overflow; ids over 2³¹ count as none.
- [x] `android:allowBackup="false"`.
