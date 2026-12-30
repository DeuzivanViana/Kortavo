# Text that moves, short captions, points where they belong

Asked for by the author on 2026-12-30: at least 50 ways for a text to appear, more fonts and looks, captions that do not fill the
screen with whole phrases, points of ready shapes as in Alight Motion, and no small slips when a point is touched.

## Decisions

* **Short captions.** `CueLimits::words` comes from a preference, three at first. A phrase of four is cut 2 + 2, not 3 + 1. A caption
  stays until the next one unless there is a pause. The captions panel has the same choice for what is there: cues are put
  together and cut again by the times of their words.
* **Entrances.** One table, `render/entrances.cpp`. An entry is a pose, what it moves (text, words, letters) and who goes first
  (`Order`). Poses are shared, so a new combination is one line. New in `Pose` for pieces: sliding behind an edge, stretching, leaning,
  flash, split colors, squares, grains. `scrambled` is for the whole text.
* **Said, then shown.** With "One by one", letters now come when their word is said too, not only words.
* **Tiles that move.** `Samples` paints twelve pictures of each movement when it is on the screen, and forgets the oldest over 320.
* **Fonts.** Twenty from Google Fonts, unchanged, put into the program by the assembler: no unpacking, the same on every system.
* **Looks.** A second color, glow and a color for the shadow, painted by `TextArtist`.
* **Points.** `OutlineEntry::draw` marks the nodes. `edit::fittedBetween` puts exactly one curve between two of them, with one line
  through each round node. A circle has four, a petal two, a wave one on each hill. A drawing by hand still gets fitted freely.
* **Slips.** A point moves only after the finger has gone 22 units, 12 when it was chosen already, and starts without a jump.

## Not done

Movements for lines, spacing between letters, fonts from a file of the user.
