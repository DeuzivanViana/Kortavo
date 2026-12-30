# Stage 6: scenes in three dimensions

Asked for by Deuzivan on 2026-12-30, "as in Alight Motion": a 3D camera, 3D scenes, 3D files in them, all rendered in the export.

**The camera is a clip.** It lies on an effect track, so it has a beginning, an end, keyframes, undo and a place in the timeline without anything new. While one is at the playhead, everything is seen through it: main clips, overlays, shapes, texts and models. Captions, and clips with "Stays on the screen", are not. It moves across, down and forward, orbits what is in the middle, rolls, zooms like a lens, puts what is away from its focus out of focus, and has fog and a light. Without a camera the picture is the one there always was.

**Every clip has a depth**, beside across and down, and can be turned all the way around.

**Models are clips on overlay tracks.** Eight forms made here (cube, ball, cylinder, cone, pyramid, ring, gem, tile), stretched in each direction, in a color, or with a picture or a video on their faces; and files: GLB with its colors and pictures, OBJ and STL.

**What lies before what.** Layers are ordered from far to near and drawn one over the other. Of two layers, one is behind the other when it is on the far side of the other's plane; models among themselves go by distance. Models next to each other in that order are drawn together with a depth buffer, so they can go through each other. A flat picture cannot cut through a model.

**Approaches considered.** One depth buffer for everything would let pictures cut through models, but soft edges, blends, masks and effects would all break at it. An engine such as Filament does much more, and adds tens of megabytes for a part of the program. Drawing layers in order keeps every effect working in space.

**Files from anywhere are not trusted.** Every number of a model is checked against the size of the file, and there are limits for triangles, nodes and pictures.

**Left out for now:** shadows that fall on other things, animations and skeletons inside of GLB files, Draco compression, materials of OBJ files.
