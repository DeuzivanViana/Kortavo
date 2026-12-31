# Effects for edits, glitches, and a rhythm for all of them

**Why.** Short edits live from what happens on the beat: light, a zoom, a shake. The effects that pulse here have a speed of their own and do
not know the music. There are also few for this kind of movie, and only three that look like a broken screen.

**Goals.** 25 or more effects for edits of any kind (cars, sport, fashion, games, travel, anime), 25 or more glitches and screens, a rhythm that
is modular, and a lock that shows whether it is open. **Not now:** captions, depth of overlays, the computer (later deliveries).
**It would be a failure** if a saved project looked different, or a flash came beside the beat.

## Approaches

1. *The strength of any effect follows a rhythm* (chosen). `EffectUse` gets a `Timing`; `planFrame` works out the strength, so preview and export
   agree and shaders stay simple.
2. Only new effects know the beat. Less work, but "Blur on the beat" would need an effect of its own.
3. Keyframes are written at each mark. Editable, but hundreds of them, and all wrong when the music moves.

## Rhythm

| By | Hits come |
| --- | --- |
| Always | never: as before, and the start of every effect that exists already |
| Speed | so many times a second |
| Marks | at the marks of the project, from Auto beat or set by hand at the playhead; without any, by speed |
| Points | at moments of this effect alone, set at the playhead |

Each hit is at once at full strength and fades within `lasts`. `every` uses each second, fourth or eighth mark; `shift` makes hits earlier or later.
Shaders get `since`, the seconds since the last hit (below 0 without a rhythm), and `count`. Points belong to the clip: they are cut, moved and
retimed with it. Inside of a group the marks of the whole movie count, where the group lies.

New effects of the group "Beat" begin with Marks. Heartbeat and Strobe follow `since` when they get a rhythm.

## Groups

"Beat", "Aura" and "Glitch" come first in the browser. Glitch, Video tape and Old screen move to "Glitch". Each group has a file, as transitions do.

## Lock

The open lock is drawn clearly open. The column at the left of the timeline shows a closed one for a locked track and a faint open one for others,
and the tool of a clip shows its state.

## Tests

The rhythm, cutting, saving and damaged files in `kortavo_tests`; every shader compiled and painted with a program linked to the compositor.
