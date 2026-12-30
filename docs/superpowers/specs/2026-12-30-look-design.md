# Stage 3: themes, the timeline's sections, and the export screen

Asked for by Deuzivan on 2026-12-30, who gave a free hand for the details.

**Themes.** The settings get tabs; the first holds ten themes and "As the phone", each drawn as a small editor in its own colors. A theme is one line in `ui/theme.h`; a test checks that its texts can be read. The choice of older versions is kept.

**Timeline.** Every track has a strip in the color of its kind over the whole width, a line parts the sections, and a column at the left names them and hides or silences a track with a tap. Overlay, text and audio have a place even while they are empty, which adds the first one. Seconds go down as soft lines.

**Export.** The movie grows cell by cell along a Hilbert curve. Where it is not done yet, a Julia set folds the frame being drawn, so the fractal is made of the movie. It is drawn at 480 pixels at most and about 15 times a second, because the chip is busy with the movie. Below: frame, time, speed with a graph, elapsed and left, size written, picture, bit rate, encoder and chip. The worker hands over a small frame every 0.7 seconds through `engine::ExportWatch`.

Later the same day the author asked for the fractal to go: only the squares of the movie stay.

Approaches considered for the animation: a mosaic of thumbnails (cheap, no fractal), or a fractal zoom that ignores the movie. Making the fractal of the movie itself says more than either.
