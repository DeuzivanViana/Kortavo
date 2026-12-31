# Curves of speed and smooth slow motion

Asked for by Deuzivan on 2026-12-31, in a list of features approved together. The choices below are Claude's.

**What one sees.** Speed has two pages, "One speed" and "Curve". The curve lies over the part of the file the clip shows: ready ramps,
points to drag, one more or one less at the playhead, and the length the clip gets. "Smooth slow motion" makes up pictures between those of
a video wherever it is slower than it was filmed.

**Where a curve lives.** Its points belong to places in the file (`timeline/speed_curve.*`), and the speed goes evenly from one to the next.
Considered:

* the speed as an `Animated` over the time of the clip, as ARCHITECTURE.md once planned: every change of the speed would move the points, and
  a cut would have to make two curves;
* points in the file: a cut, a trim and a reversal leave them where they are, and time and place are found by formula, forth and back.
  This was taken.

Keyframes and the ranges of effects stay with what is seen when the speed changes. Sound asks the same formula, so it cannot drift.

**Pictures in between.** Considered: laying the two pictures over each other (cheap, but whatever moves is seen twice), a neural network
(tens of megabytes, too slow on most phones), and finding the movement on the graphics chip. The third was taken: `gl/in_between.*` looks for
the movement both ways, from small pictures to larger ones, once for each two frames. What only one of them shows comes from that one;
where nothing can be found the two are blended; and where another scene begins it changes at once. Preview and export do the same.

**Limits.** Very fast or blurred movement and fine repeating patterns can still bend. It is off until it is asked for.
