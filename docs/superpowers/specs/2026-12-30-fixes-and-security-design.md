# Stage 1: security and fixes

Approved by Deuzivan on 2026-12-30, in the project thread. First of six stages; the others (precision, looks, rhythm and captions,
portable projects, 3D) get a design of their own.

**Why:** Kortavo is for people who make technical edits on a phone. What it says must be true (progress), what it does must be
where one looks for it (effects), and a project from another phone must be safe to open before stage 5 lets one in.

## What changes

- **Security:** Android's backup of the app is off. A project cannot name files outside its own folder. A damaged project is refused or
  repaired, and never ends the program. Permissions, downloads and file reading are reviewed: what is clear is fixed, the rest is
  reported for Deuzivan to decide.
- **Progress:** Level and Beats show how far they are. The export counts once from 0 to 100%, with the copy into the gallery in it.
  Others that stood still or began again (imports, cut silences) do the same.
- **The bar that floats over the editor:** an empty message, shown when *Share* or *Save to…* work. An empty message is none.
- **Effects:** the panel always opens with the list, and an effect that is added appears there. A tap on it opens its settings.
- **Playhead:** after a strong throw it stops in about half a second. It took more than two.
- A test for each that can be tested without a phone.

## Approaches

These are faults in single places, so each is mended where it begins. Hiding the bars that do not move, or showing them without a number,
would have been less work, but would leave the user guessing. No other way was worth weighing.

## Not in this stage

Themes, the look of the timeline and the export, automatic marks, 3D, and anything in NativeForge's own `runtime/`.
