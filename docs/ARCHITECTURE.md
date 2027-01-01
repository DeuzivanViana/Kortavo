# How Kortavo is built

The program is meant to grow. So the question behind every decision here is: *when the next feature comes, how many files that
already work have to change?* For most features the answer is one, the table the feature is added to.

## Layers

The program is in `app/src/main/cpp`, and paths here begin there. Each folder of `src/` is a layer. It may only include the ones it points to, directly or further down.

```
base      results, time, worker jobs, files, text
timeline  what a project is: tracks, clips, looks, keyframes      -> base
edit      what can be done to a project; undo; snapping           -> timeline
captions  cues, languages, subtitle files, how a recognizer plugs in -> edit
speech    the recognizer: whisper.cpp                             -> captions
model     bodies as triangles: forms, and glTF, OBJ and STL files with their materials  -> base
media     what is asked of codecs, as interfaces                  -> timeline, model
audio     mixing, stretching time, loudness and beats             -> media
render    what is seen at one moment; tables of effects           -> captions, media
vision    finds people in pictures: a small neural network        -> base
storage   projects as JSON in folders, or in one file to travel   -> timeline
engine    playing, previews, thumbnails, exporting, listening     -> audio, render, vision
gl        the compositor, with OpenGL ES 3                        -> render
studio    a project while it is open; importing; captioning       -> engine, storage
ui        screens, panels and gestures, on a Canvas               -> studio
platform  SDL, Android and the desktop, behind interfaces         -> ui, gl
main.cpp  creates everything and connects it
```

* Only `platform/` and `main.cpp` know SDL and Android, and only `gl/` and `platform/` OpenGL. Everything else runs in the tests.
* `ui/` never sees the compositor and `gl/` never sees a button.
* `CMakeLists.txt` makes each layer a library, and `tests/layering_test.cpp` reads every `#include` and fails when one points the
  wrong way. The picture above cannot quietly stop being true.

## Around the program

The repository is an Android Studio project in the format that NativeForge exports. `app/build.gradle.kts` builds `app/src/main/cpp` into
`libnf_program.so`; `nativeforge/nativeforge.cmake` gives that build the libraries and flags it has on a phone, and `runtime/` has the
activity that starts it. The `CMakeLists.txt` and `nativeforge.json` at the top are for NativeForge itself and for a computer.

Some settings are therefore in two places. Change both:

Three things around the program are Kortavo's own, in `app/src/main/kotlin`: the splash screen, `SharedMedia`, which brings what other apps
share, and `WorkService`, which keeps an export alive while another app is on the screen. The launcher runs in the main process and the
program in `:runner`, so shared files travel with the intent that starts the program, or with a later one when it runs already. For that
`runtime/` has two small changes that an export from NativeForge does not have: `extend` in `ProgramLauncher.launch` and
`SdlProgramActivity.onLaterIntent`. Google Play asks for a declaration of what the foreground service is for.

| Setting | Gradle | NativeForge |
| --- | --- | --- |
| id, version, target API | `app/build.gradle.kts` | `nativeforge.json`, `export` |
| name, permissions, orientation | `app/src/main/AndroidManifest.xml` | `nativeforge.json`, `export` |
| libraries, compiler flags | `nativeforge/project.cmake` | `nativeforge.json`, `packages` and `compilerFlags` |

## From a project to a picture

`timeline::Project` is a plain value: it can be copied, compared and saved, and holds no picture and no decoder. Everything else
follows from that.

1. `render::planFrame` turns a project and a time into a `FramePlan`: which layers, where, with which effects. No pixels yet, so the
   tests can read it.
2. `render::FramePainter` paints a plan. It asks a `media::FrameProvider` for the pictures.
3. The provider is the only difference between preview and export. `engine::PreviewFrames` never waits and gives the nearest picture
   it has. `engine::ExactFrames` waits for the right one. The export therefore looks like the preview, because it is the same code.

## Sound

`audio::Mixer` is the one way from a project to sound, for the preview, the export and whoever listens. A `VoiceCleaner` sits between
the file and the `TimeStretcher`, so noise is found in the sound as it was recorded. Clips with `Sound::duck` are mixed last: the
`Ducker` hears all the others first. Both know the past, so after a jump the mixer goes through the second and a half before it;
otherwise a movie exported backwards, which jumps at each block, would sound different.

## Rhythm

Any effect can hit with the music. `timeline::Timing` in an `EffectUse` says by what: a speed, the marks of the project (`Project::markers`, from
Auto beat or set by hand), or points of its own. `timeline::hitAt` works out how strong it still is, `planFrame` multiplies the strength with that,
and shaders get `since` and `count` besides. Points are times in the clip, so whoever cuts or retimes a clip moves them (`movePoints`).

## Groups

A `timeline::GroupContent` is a clip that holds tracks of its own, so everything a clip can do, a group can. `render::planTracks`
plans its inside like any other tracks, the compositor paints that plan on a see-through canvas and goes on with the picture,
and the mixer does the same with its sound. To edit the inside, `edit::openGroup` gives it as a `timeline::Project`:
`studio::Session::project()` is that project while the user is in there, and `whole()` is always the movie. No panel needs to
know about groups. Every change goes back with `edit::closeGroup`, so undo and saving only ever see the whole.

## Depth

`timeline::CameraContent` is a clip on an effect track. When there is one at a moment, or a body, or a clip with a depth, `planFrame`
gives each layer a `render::Placement`: where it is for the eye. It then sorts the layers from far to near (`liesBehind` in
`render/space.cpp` says which is behind which), and the compositor draws them one over the other as always, so blends, masks and
effects work in space too. Without any of these there is no placement, and nothing changes. Bodies that follow each other are drawn
into one `gl::Room`, with a depth buffer and smooth edges, and can go through each other.

The camera hangs on an arm: `x`, `y` and `depth` are where the arm holds on, `orbitX` and `orbitY` turn it, `z` makes it shorter, and
`lookX`, `lookY` and `roll` turn the camera at its end. Flying moves the place the arm holds on to, along the directions of the eye
(`Matrix::undone`) or of the scene. `render::sceneAt` tells where everything stands, for `ui::SceneMap`, which shows it from outside.
Numbers that make one pose get their keyframes together (`edit/together.h`), so that a change of one moment leaves the others alone.

Pictures stay on the graphics chip all the way on a phone: the decoder writes into a hardware buffer, the compositor reads it as a
texture, and the encoder's input is what it paints on.

Colors are changed in one pass of the layer's shader: the LUT, the adjustments, the curves, the hues, and the filter. Curves and hues
(`timeline/grading.h`) are worked out into a small table by the compositor, which keeps it while they stay the same. A LUT is a file of the
project like a video (`AssetKind::Lut`), and `render::neededLuts` tells which ones a frame needs.

A shape stays a formula until the very end: `render::shapeAt` works out its outline as points, and one shader measures the distance to
them. So a shape is sharp at any size, and a new outline needs no new shader. An outline of the user (`timeline::Path`) can have
thousands of lines, so `gl::ShapeBands` sorts them into strips, and each strip only looks at its own. Texts that move by letters are drawn once into a texture,
and only the pieces of it move.

A free mask is a `timeline::Path` too. `render::maskAreaAt` gives its lines, the compositor measures the distance to them once into a small
texture, and the layer shader reads it there: a soft edge then costs nothing more, and it is only drawn again when the form changes.

Motion blur is not guessed from a speed. `render::planFrame` works out where the layer is at some moments while the shutter is open
(`Layer::smear`), more of them the farther it goes, and the compositor takes the mean of all. What a clip's keyframes, movements, letters, pins
or a camera do to its place is in there without knowing of it. The picture itself, such as that of a video, stays that of the middle.

`engine::PreviewFrames` keeps a decoder when its clip is cut in two or another clip of the same file comes, and shows a rough picture
(`VideoReader::frameBy`) until the exact one is there. The pictures on the way from one to the other are only shown
while the movie plays: with a finger that has stopped, they would look like a movie that goes on by itself. While a finger runs over the timeline the picture is painted smaller.

A phone's decoder can begin only at a sync point, which may be seconds back. `media::FrameWalk` decides when that is worth it, and
it is tested without a phone. The rule: nothing that plays may send a decoder back for a time that is only a little earlier.
For the same reason the time of `engine::Player` never goes back while it plays, and `Session::play` waits a moment for the
picture before the sound begins; `engine::Player::prepare` mixes in the meantime, so that both begin together.

A slow clip may want pictures its file does not have. `media::FramePairs` then keeps the two around the moment, and `gl/in_between.*` finds
how everything moves from one to the other and shows it on its way. The movement is looked for once for each pair, not for each frame.

What a phone decodes shares one chip. While a movie plays, `engine::AssetPreviews` therefore decodes nothing (`allow`), light copies
wait, and a sound file stays open when the playhead goes to another place in it. As ExoPlayer does, decoders are told that somebody
waits for them (`priority`, `operating-rate`). Utilities > Player stats shows how well a phone keeps up.

A phone is shared with other apps, which take its time and its memory. Sound therefore has a third of a second ahead in the phone
(`platform/android_speaker.cpp`, AAudio; SDL's way had 43 ms) and up to 0.7 seconds in `engine::Player`. `ui::App` looks at the memory of
the phone every five seconds and listens to Android (`onTrimMemory`); when little is left, what is not on the screen goes: samples,
thumbnails, decoders. `engine::Samples` paints only tiles that are seen and gives its graphics back after
five seconds without work. While a movie plays it decodes nothing, rests four times as long as it works, and shows each tile still before any of them moves.

Videos over 1080 rows get a light copy in the background (`engine::LightCopies`: 540 rows, every picture whole), and only the preview reads it.
`ExactFrames` has no way to it, so nothing of a copy can get into a movie. A decoder that fails is not the end of a video:
`VideoReader` says so with a null, and the preview opens the file again.

While playing, `ui::FramePace` measures how fast frames come and draws the preview with fewer rows on a phone that cannot keep up. The
export is not touched by it.

Sound goes through `audio::Mixer`, for the loudspeaker and for the file. While playing, the sound is the clock and pictures follow it.

## Which thread does what

| Thread | Work |
| --- | --- |
| the screen | events, the interface, painting the preview |
| one for each video on the screen | decoding for the preview, ahead of time |
| one that closes | ends decoders nobody needs, which takes a phone a moment |
| two for thumbnails, one for waveforms | `engine::AssetPreviews`, first rough and then exact, and `engine::Waveforms`, in pieces of 10 s, what is on the screen first; kept in `previews/` of the project |
| samples | the small pictures of effects and filters |
| two for the gallery | `studio::GalleryShelf`: the list of what is on the phone, and the small pictures of what is seen; from the first look on |
| one for light copies | `engine::LightCopies`, one video after the other; it waits while somebody works with the preview |
| the sound's | `audio::Mixer` fills the buffer of `engine::Player`, which opens and closes the loudspeaker |
| the loudspeaker's | takes from that buffer, and fades where there is nothing more, so that no gap clicks |
| one that saves | `studio::Saver` writes the project |
| one for each 3D file and each LUT | `engine::FileShelf` reads it once |
| one for each export's notice | `studio::WorkNotice` tells the notification how far it is; the screen's thread stands still out of sight |
| workers | one job each that the user waits for, or not: exports, captions, imports, the reverser, the stabilizer, the follower, the one that finds people, with up to three more to share its sums |

Those that are not urgent step back (`base/threads.h`), so that the finger and the sound come first.

## Reverse and the stabilizer

Both look at a file once and keep what they found, so the preview stays quick.

* **Reverse.** Decoders only go forwards. `engine::reverse` writes the part a clip uses into a file in which every picture stands
  alone, and reads that one backwards into the file that stays. `Asset::reversedOf` remembers where it came from, and
  `edit::turnAround` changes the clip from one file to the other.
* **Stabilizer.** `engine::findMotion` compares each small gray picture of the video with the one before (Lucas and Kanade's method on
  copies of several sizes, with doubt about what moves in front) and adds the movements up to a `timeline::MotionPath`.
  `render::steadyAt` smooths it at the moment that is drawn and says how to move, turn and enlarge the picture so that it follows the
  smooth path and no edge gets into sight. One uniform of the layer shader does the rest.

## Pins

A layer can go along with something that moves in a video. The parts know little of each other, so each can be used alone:

* **Target.** `engine::TargetFollower` follows what is in a box from picture to picture: spots inside of it by Lucas and Kanade's
  method, there and back, and what most of them agree on. Pictures of how it looked say when that went wrong, and where it is again.
  `engine::followTarget` does it for a file, on from the chosen moment and back from it. The `timeline::Target` belongs to the
  `Asset`: all clips of the file have it, and any number of layers can use it. `edit::correctTarget` replaces the way from a moment on.
* **Pin.** `Clip::pin` says which target, and what the layer takes from it: place, size, rotation, whether it hides. The layer keeps
  its own numbers, which say where it is while the target is at `Pin::from`; so keyframes and fingers work as always.
* **Carry.** `render::carryAt` works out what a pin does at one moment, through all that is done to the video (`render::Ground`: crop,
  stabilizer, mirror, place). Nothing is written into the project, so a layer stays with its target when the video is moved, cut or
  slowed down. Clips are looked for on the same tracks: a pin does not reach out of a group.

## Effects

`Look::effects` is a list of `EffectUse`: an entry of the table, its strength, up to three dials, a color and a stretch of the clip.
The first one gets the picture of the layer and each other what the one before it made. `render::planFrame` leaves only those that work
at the moment, and the compositor goes from one texture to another. Dials belong to their entry, so panel, keyframes and file need
nothing for a new effect.

## Green screens and colors

`Look::chroma` has the colors that go and its numbers; `edit/keying.h` changes the colors and gives each way its beginning. The layer
shader does it in three steps: `stays` compares a pixel, `matte` looks around it to move and soften the edge, `withoutSpill` takes the
light of the wall off. `render::inspected` leaves only that clip in a plan, as its file has it or as a matte. A panel asks for it with
`Panel::inspection`, so it is never part of the project or the movie.

Every row of colors is `drawColors`, whose wheel opens `ui/color_panel.cpp` over the panel. Its changes go through the same function as
a tap on a dot, inside `Session::inOneStep`, so a finger that moves is one step to undo.

## Thickness of flat layers

`Look::solid` makes a body out of any flat layer, and says what is seen from behind. `Compositor::drawSolid` first draws the layer as it is from
in front, with its whole look, on a texture of its own. `solidShader()` then follows the look of each pixel back into the layer
(`render::sightOf`) and stops where that texture, pulled into the depth, is solid. So masks, keys and cut-outs have sides too, only the pixels that
do not meet the front take steps, 72 at most, and nothing is drawn twice.

## Cutting people out

`vision::PersonNet` runs the model of Robust Video Matting, without a library for it: `vision/convolution.cpp` has the only sums that
take time, and `person_net.cpp` the order of the layers. The model remembers the pictures before, so it goes through a video once, in
order, and what it finds is kept:

* `engine::findPeople` paints each picture of the file small (384 or 512 pixels on the longer side), and `media::MatteWriter` writes the
  mattes beside the video, each with the time of its picture. About 10 MB hold a minute. `Asset::cutouts` says which file knows which stretch, and the file
  is saved, packed and tidied up like the video itself.
* `Look::cutOut` turns it on. `planFrame` names the matte, `FrameProvider::matte` gives the one of the very picture that is shown, and
  `cutOut` in the layer shader makes the coarse matte follow the edges of the picture and takes the old background out of their color.

A reversed file is a file of its own and needs a look of its own. `models/person.bin` is made by `tools/pack_person_model.py`, and
`tests/cut_out_test.cpp` compares its result with that of the original in ONNX Runtime.

## Backgrounds

A `timeline::BackdropContent` is a formula, not a file: a pattern, what bends it, three colors and some numbers. `render::patternAt`
gives them for one moment, and `gl/pattern_shader.cpp` makes one program of the pattern and the warp. The warp moves the place that is
asked for, and the pattern measures its lines on the canvas afterwards, so they are as thick and as soft however much they are bent and
however large the movie is. Any pattern therefore goes with any warp. `start` counts in the time of the movement, which is why both
halves of a cut backdrop go on where the other ends. The panel of a backdrop plays its clip over and over (`Panel::update`).

Favorites and what was used last are kept by `storage::Shelf`, in `shelf.json` beside the preferences. `ui::StorageView` measures the
projects on a worker and clears only what can be made again or is a copy, and only while no project is open.

Backgrounds the user saves are kept by `storage::BackdropStyles` for all projects, in `backgrounds.json` beside the preferences.

## Fonts of the user

`storage::UserFonts` keeps them for all projects, in `fonts/`. The id is made of what is in the file, so a text finds its font on another
phone, and a packed project takes the files along. `platform::FontBook` asks for the file by the id; where it is missing, the standard
font takes its place.

## Templates

A template is a project in a second `storage::ProjectStore`, `Tools::templates`, and `storage::copyProject` goes from one to the other.
`edit/places.h` finds what can be exchanged in any project: stretches of videos, photos, and texts. What is locked is none, and no
clip changes its length when its place is filled. `ui/swap_panel.cpp` shows them, and `ui/media_panel.cpp` finds the files.

## Points

`studio::toPath` turns a shape or a text into a `timeline::Path`. A shape gives its corners; letters are painted large, and
`edit::traced` follows the border between light and dark. In both cases `edit::fitted` finds few curves through many points.
`edit/points.h` has the changes, one function each, and `ui/point_panel.cpp` the fingers.

`edit::freeMask` does the same for a mask. The panel knows shapes and masks only by an entry each (`Formed`): where the path is and how it lies on the screen.

## On a computer

`Viewport::hasMouse` says that there is a pointer; in a wide window `EditorScreen::drawAtDesk` (`ui/editor_desk.cpp`) then places the
parts as a program of a computer does. The panels are the same on both. A phone has one stack of them, a computer two: the library,
which adds to the movie, and the properties of what is selected; `Panel::isAboutClip` says where a panel belongs. A page of the
library is a line in the table of `ui/library.cpp`, and the properties follow the `Section` of each tool in `ui/tool_bar.cpp`. Keys are in one table, `ui/shortcuts.cpp`: the window asks it what a letter means, and the list in the
program is made of it. A new shortcut is a line there, a `Key`, and a case in `EditorScreen::onShortcut`. The wheel is an area
like any other touch (`TouchMap::onWheel`), and every list has one because `Painter::scroll` sets it. See [DESKTOP.md](DESKTOP.md).

## Fingers

While a frame is drawn, `ui::TouchMap` notes what can be touched where. The window only passes on each finger with its number, and
`ui::Gestures` decides what they do together: one has a `OneFinger`, which tells a tap, a drag and a hold apart, and two pinch. An area
whose drag goes along with others, as the pads that fly the camera do, says so with `Drag::goesAlong`: then each finger keeps the area
it came down on, and one that comes down elsewhere after them does nothing. What such a drag changes has to add up with what the others change meanwhile, and only the last one may call
`Session::release()`, or undo would take back a part of it: see `flight` in `ui/camera_panel.cpp`.

## Editing

`edit/operations.h` has a function for each thing that can be done to a project. `edit::Editor` runs them on a copy and keeps the
old one: that is the whole undo. An operation that fails leaves nothing behind, and one that is added needs no undo code. The old ones
are kept as `edit::Snapshot`s, which share every clip and file that did not change from one step to the next: a step costs what it
changed, not the whole project.

`studio::Session` offers this to the screens in three forms: `change()` for what ends at once, `tweak()` for a slider, and `drag()` for
a finger, which starts from the same project every time. The last two are one step to undo.

## Where to change what

| To add... | Write | In |
| --- | --- | --- |
| an effect, a transition, a filter | an entry with its GLSL and dials, or its numbers | `render/effects.cpp`, `transitions.cpp`, `filters.cpp` |
| something to do with points | a function, and a button | `edit/points.cpp`, `ui/point_panel.cpp` |
| an entrance or a movement | an entry with a function of time, for the clip, its words or its letters, and for an entrance who goes first | `render/entrances.cpp`, `render/loops.cpp` |
| a way between two keyframes | an entry with its curve | `timeline/easing.cpp` |
| an outline of a shape | an entry with its corners, and its nodes where it is round | `render/outlines.cpp` |
| a ready shape or a ready text | an entry that sets the values | `render/shape_presets.cpp`, `render/text_presets.cpp` |
| a number that keyframes move | a field, and an entry | `timeline/clip.h` or `look.h`, `timeline/properties.cpp` |
| a body, a way for the camera to go | an entry with its triangles, or its keyframes | `model/forms.cpp`, `edit/camera_moves.cpp` |
| a kind of 3D file | a reader | `model/model_file.h` |
| a pattern of backgrounds | an entry with its formula and dials | `render/patterns.cpp` |
| a way to bend them | an entry with its formula | `render/warps.cpp` |
| a palette, a ready background | an entry | `render/backdrop_presets.cpp` |
| a font | an entry, and its file: in `fonts/` with its license, or one of the system | `render/artwork.cpp`, `platform/own_fonts.cpp`, `platform/font_book.cpp` |
| a tool | an entry of the table, and an operation | `ui/tool_bar.cpp`, `edit/operations.cpp` |
| a utility | an entry of the table | `ui/utility_panel.cpp` |
| a format of the movie | an entry | `ui/formats.h` |
| a setting | a field, and a row | `storage/preferences.h`, `ui/settings_view.cpp` |
| a control for several fingers at once | `goesAlong` in its `Drag` | the panel; see *Fingers* above |
| a panel | a `Panel` | `ui/panels.h` and the file it belongs to |
| a kind of clip | a struct in `Content` | `timeline/clip.h`; the compiler then asks for its name, its drawing and its file. Other places ask `clip.as<...>()`: look for a kind like it |
| something every clip has | a field | `timeline/look.h`, `storage/project_json.cpp`, `render/frame_plan.cpp` |
| a language to choose | an entry | `captions/languages.cpp` |
| a speech recognizer | a `captions::Transcriber` | `transcribers()` in `main.cpp`; see [CAPTIONS.md](CAPTIONS.md) |
| a subtitle format | a reader and a writer | `captions/subtitle_file.cpp` |
| a part of a look to copy | an entry that says which clips take it, and gives it | `edit/look_parts.cpp` |
| a ready ramp of speeds | an entry with its points | `edit/speed_ramps.cpp` |
| something to do with several clips | a function, and a button | `edit/several.cpp`, `ui/together_panels.cpp` |
| favorites for another list of pictures | a `Front` in its panel | `ui/panel.h`; the name in the file is in `nameOf`, `ui/panel.cpp` |
| something to ask the phone | a method in `studio/phone.h` | both phones in `platform/`; what only Java can do goes into NativeForge's android-bridge first, or into a class beside `PhoneGallery.kt`, which `platform/own_class.h` finds and `platform/android_class.h` calls |
| a color, a corner radius | | `ui/theme.h` |
| another theme | an entry in the file of its family; a family is a line in `kThemeFamilies` | `ui/*_themes.h`, `ui/theme.h` |

New files are picked up by CMake on their own. Effects show up in their panel, with a picture of what they do, without another line.

## Rules that keep it simple

* **Errors are values.** What can fail returns a `Status` with a sentence for the user.
* **Threads wake the screen with `SdlWindow::wake`.** It must not use `SDL_PushEvent`: that waits for whoever watches events, and the one
  that is told when the program leaves the screen waits for the threads.
* **The screen never waits.** Long work goes to a `studio::Worker`: it gets a `Progress`, touches only what it was given, and what
  follows runs back on the thread of the screen.
* **Each thread has its own.** A reader, a mixer or a painter belongs to the thread that made it. What crosses threads is a value or
  is shared and never changes.
* **A frame is drawn from the state, all of it.** While drawing, a screen notes what can be touched where (`ui::TouchMap`), so what is
  seen and what reacts cannot disagree. Nothing is drawn while nothing changes.
* **Nothing is half done.** Projects are written under another name and renamed when complete, and an export that fails is deleted.
* **A project is a folder** with everything it uses, so it survives when the gallery is tidied up.
* **A file may lie.** What comes from outside (projects, subtitles, names) is repaired or refused with a `Status`, never trusted: a project
  reaches only the files in its own folder, and a name becomes a file through `files::safeName`.
* **What is newer is left alone.** A project of a newer Kortavo is refused, and listed with the reason, because saving it would drop
  what this version does not know. So raise `kProjectVersion` (`storage/project_json.h`) with everything an older one would lose.
* **The list of projects reads no project.** Beside each `project.json` lies `summary.json`, with its name and length. It only saves
  time: it says which file it was made of, and is made again when that changed.

## Tests

`tests/` needs no window, no phone and no codec. `ui_test.cpp` drives the whole program by what is written on its screen: it taps
the +, adds a video, exports it and looks at what the encoder got. `edit_test.cpp` also throws thousands of random edits at a
project and checks after each that it still makes sense. Add a test there for a feature, and one beside the layer for the logic.

`tests/drawing/` is a program of its own, `kortavo_drawing_tests`, which draws with the real `gl` and `platform`. It needs OpenGL ES,
but no window and no graphics card: Mesa is enough. Both run on GitHub for every pull request (`.github/workflows/tests.yml`). Part of a
name runs only the tests that have it: `kortavo_tests undo`.
