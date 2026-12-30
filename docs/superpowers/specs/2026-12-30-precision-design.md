# Stage 2: precision

Approved by Deuzivan on 2026-12-30.

**Edit points.** The magnifier lies on the left with rounded corners and can be hidden; the pad then takes the whole width. Two arrows walk from point to point and tell where one is ("3 of 10"). A lock keeps the picture for choosing only: points then move from the pad alone. A magnet lets points stick to the middle of the shape, to the lines of the other points, and otherwise to a grid of 1/40 canvas height; handles stick every 15 degrees. The three choices are remembered in the preferences.

**Transform.** The sliders stay. A button changes to a second layout, remembered too: tabs Move, Size, Turn and Tilt, an area to drag in, and the values to type with their keyframe diamonds.

**Keyframes.** The curve becomes a graph as wide as the panel: a soft grid, the values and times on its sides, the playhead as a dot, and the speed as a faint second line.

Approaches considered for sticking: whole-shape rulers on the preview (much to draw, little room on a phone), or guides that appear only while something sticks. The second was taken.

The arithmetic of sticking is `edit/point_snapping.*`, without any screen, so that it can be tested.
