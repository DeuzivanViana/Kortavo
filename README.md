# Kortavo

A video editor for Android phones, written in C++20 with SDL3, OpenGL ES 3 and Android's own codecs. Layers, keyframes, a stack of
effects, shapes you form point by point, and captions the phone writes itself. No account, no ads, no watermark, and your videos never leave the phone.

It is developed and built with [NativeForge](https://github.com/DeuzivanViana/NativeForge), a C and C++ IDE that compiles on the phone.

On a phone:

<p align="center">
  <img src="docs/screenshots/phone/text.jpg" width="32%" alt="Text: ready styles to choose from, over a video of a sunset at the sea">
  <img src="docs/screenshots/phone/camera.jpg" width="32%" alt="The camera of the scene: flying, lifting and looking around a video and a text in 3D">
  <img src="docs/screenshots/phone/animation.jpg" width="32%" alt="Movements for a text to come in, go out or keep">
</p>
<p align="center">
  <img src="docs/screenshots/phone/transitions-fade.jpg" width="32%" alt="Transitions: the ones that fade">
  <img src="docs/screenshots/phone/points.jpg" width="32%" alt="Bending a shape by its points, with a magnifier and snapping">
  <img src="docs/screenshots/phone/transitions-move.jpg" width="32%" alt="Transitions: the ones that push and whip">
</p>
<p align="center">
  <img src="docs/screenshots/phone/backgrounds-grids.jpg" width="32%" alt="Moving backgrounds: grids and cloths">
  <img src="docs/screenshots/phone/captions.jpg" width="32%" alt="Captions being written on the phone, with the progress and the words so far">
  <img src="docs/screenshots/phone/backgrounds-lines.jpg" width="32%" alt="Moving backgrounds: lines, waves and maps">
</p>

More of it, from the computer build:

<p align="center">
  <img src="docs/screenshots/home.jpg" width="32%" alt="Home: the last project large, the others below, and a round button in the middle for a new one">
  <img src="docs/screenshots/editor.jpg" width="32%" alt="Editor: preview and a timeline with a section each for video, overlays, text, captions and music">
  <img src="docs/screenshots/scene.jpg" width="32%" alt="A 3D scene: a cube with a photo on its faces, a ball and a ring, seen through a camera">
</p>
<p align="center">
  <img src="docs/screenshots/filters.jpg" width="32%" alt="The filters, in groups, each shown on the video">
  <img src="docs/screenshots/effects.jpg" width="32%" alt="The effects, in groups and with a search">
  <img src="docs/screenshots/effect.jpg" width="32%" alt="One effect: its settings, color and stretch of the clip">
</p>
<p align="center">
  <img src="docs/screenshots/keyframes.jpg" width="32%" alt="Keyframes: the size of a title over time, with the curve and its speed">
  <img src="docs/screenshots/transition.jpg" width="32%" alt="Choosing a transition">
  <img src="docs/screenshots/captions.jpg" width="32%" alt="Captions: how many words at a time, and the lines below">
</p>
<p align="center">
  <img src="docs/screenshots/tools.jpg" width="32%" alt="The utilities of a project: format, cutting silences, scopes and more">
  <img src="docs/screenshots/lock.jpg" width="32%" alt="A locked text: no finger moves it until it is unlocked">
  <img src="docs/screenshots/light.jpg" width="32%" alt="The editor in its light theme">
</p>

> Kortavo is young. It is tested on a computer and builds for arm64-v8a, armeabi-v7a and x86_64, but few phones have run it so far.
> [Reports](https://github.com/DeuzivanViana/Kortavo/issues) with the model of the phone help a lot.

## Features

- **A timeline with layers**: videos and photos on the main track, and over them more videos, photos, texts, shapes,
  backgrounds and effects, with as many sounds as you like.
- **Moving backgrounds**: made on the phone, with no file. 35 patterns, such as grids, tunnels, contour lines, auroras and marble, 12 ways to
  bend them softly, 24 palettes, 40 ready ones, and a die for the countless others. Lines, glow, speed and size are yours, keyframes move them, and what you make can be saved for all your projects.
- **Cutting**: split, trim, reorder by holding, duplicate, freeze, replace, reverse, slow motion and speed up to 8x with the pitch of
  voices kept. The speed can also follow a curve within a clip, with ready ramps, and slow motion can be made smooth with pictures worked
  out between those of the video. Edges snap to other clips, to the playhead, to your marks and to the beats of the music; the magnet at the corner
  of the timeline turns that off and on. A button beside the play button moves the selected clip back until it touches the one
  before it.
- **Tracking**: put a box over a face or a thing that moves, and pin texts, shapes and pictures to it: position, size and rotation,
  each on its own.
- **Stabilizer**: finds out how the camera trembled and holds the picture still, as strongly as you like.
- **Any format**: 9:16, 16:9, 1:1, 4:5 and more. A picture is seen whole, over its own blur or a color, or fills the screen.
- **A stack of effects**: 134 of them in thirteen groups with a search, up to eight on a clip, one over the other. Each has its strength,
  up to three settings that keyframes can move, a color, and the stretch of the clip it works on.
- **Effects on the beat**: any effect can hit with the marks of Auto beat, with marks or points you set at the playhead, or so many times a second. Fifteen are
  made for it, from a bloom to an impact frame, beside light and energy for edits and thirty more glitches and old screens.
- **Looks**: 88 filters in eight groups, from print film and rolls of film to night, portraits and black and white, 11 color adjustments, color curves, eight hues to change by themselves, LUTs from `.cube` files, 107 transitions in ten groups between clips that touch, also overlays and texts, crop, masks, opacity and blend modes.
- **Masks of any form**: six ready ones, from a split to a star, or a free one whose points you move, curve, add and cut holes with. The form itself changes from keyframe to keyframe, with a soft edge.
- **Green screen of any color**: a pipette takes it from the picture, up to four tones of the same wall. By hue, which keeps hair and shadows, or by the
  exact color, with the matte to look at, its black and white, shrink, feather, and the light of the wall taken off. Keyframes move all of it.
- **Cut people out** without a green screen: the phone finds them in every picture of a video, or in a photo, and what is behind them goes, or they do. A choice of fast or finer edges,
  shrink and feather, and nothing leaves the phone.
- **Any color, everywhere**: an area, a hue strip, hex, RGB or HSV, a pipette on the preview, and your own colors kept for every project.
- **Movement**: every number of a clip can go through keyframes, with a curve you bend between each two. 103 entrances and
  exits, for the clip, its words or its letters, and 15 movements that go on, each shown moving before you choose it. *Motion blur* smears them like a camera does, letter by letter too.
- **Vector shapes**: 19 outlines and your own drawing, with fill, gradient, line, dashes, glow, tilt, a line that draws
  itself, and copies in a row or a circle. All of it moves.
- **3D volume**: any video, photo, text or shape gets a thickness that follows its outline, its mask or its cut-out. The sides show its edge, a color,
  a fade, sheets or neon lines, the far end grows or shrinks to a point, and from behind it is mirrored, the right way round, one color or not there at all.
- **Groups**: put layers together and they move, turn, fade, take effects, masks and keyframes as one. Go into a group to edit its
  layers, with only them or the whole movie on the preview, name it, put groups into groups, and take one apart again.
- **Lock and link**: *Lock* keeps a clip where it lies, on the timeline and on the picture, until you unlock it; a tap on the sign of the
  main track, or a finger held on that of another, locks all of it. *Link* makes a layer or a sound move with the main clip under it, *Unlink* leaves it in its place.
- **Points**: any text or shape turns into an outline to form by hand: move, add and take away points, bend curves with
  their handles, round single corners, cut holes with more contours, and let the form change from keyframe to keyframe.
  Ready shapes get their points where one would put them by hand, the same on both sides. Points can stick to a grid, the middle and each other, and be locked against slips.
  A new shape can be made point by point, with the finger or with a cursor moved on a pad, or drawn freely.
- **Templates**: save an edit as a template and begin others with it. One panel shows every place for a video or a photo and every text; what
  you put there keeps the cuts, the effects and the rhythm. A locked layer, such as a logo, stays. It works in any project: "Swap media".
- **Texts and captions**: 84 ready looks, each with a movement of its own, 27 fonts and your own (TTF, OTF, or a ZIP of them), two colors, glow, outline, shadow, box, words that light up as they are said, in 36 ways: blurred or covered until their moment, circled by hand, with letters that spin like reels. The mark under the word being said has its own color, corners, size and thickness.
  Captions show as many words at a time as you like, from one to a whole phrase, and can be cut again later. SRT and WebVTT files go in and
  out.
- **3D scenes**: every clip has a depth, and eight forms or your own GLB, glTF, OBJ and STL files stand among them, in a color or with a
  photo or a video on their faces. Models keep their textures and materials (PBR: metal, roughness, normals, occlusion, glow
  and transparency); pick a ZIP, or the model and its textures together. A camera with keyframes flies along X, Y and Z or along its own axes, looks
  around, orbits, zooms, rolls, puts things out of focus, and has fog and a light. A map of the scene from above, from the side and
  from the front shows its way, and there the camera and every clip are moved by hand. Fourteen camera moves are ready to use.
- **Auto beat**: finds the tempo of the music, marks every beat, bar or strong hit, and cuts or fits your clips to the marks: the main ones, or those of the layer you select.
- **Captions from speech**: whisper.cpp writes them on the phone itself, word by word. It tells Portuguese from English by
  listening, also when both are spoken in one movie, and can add an English translation. Any other language goes through the clipboard: copy the lines, translate them where you like,
  paste them back. Each language has its own track and look.
- **One layer at a time**: select anything that is heard, an audio layer too, and **Cut silences**, **Captions** and **Auto beat** work with that alone.
- **Sound**: volume, leveling, fades, music that ducks while somebody speaks, voices cleaned of noise with an equalizer and a compressor, the sound taken off a video, voice-over, beats.
- **Less to do twice**: copy the whole look of a clip, or only the parts you pick, to any number of others. Hold a filter, an effect, a
  transition, a font or a background to keep it with your favorites, at the top of its list with those used last. Tap the number of any slider to type it.
- **On a computer**: a layout of its own, with the library, the player, the properties and a full timeline, keys for what is done most (**X** splits, **F1** lists them all), the wheel, and files dropped on
  the window. See [Kortavo on a computer](docs/DESKTOP.md).
- **Several clips at once**: *Select* picks as many as you like, to move, duplicate, group, lock or delete them together, or to set their volume or opacity.
- **From the gallery**: choose videos and photos there, *Share*, *Kortavo*, and a new project begins with them.
- **Export** up to 4K at 60 frames a second, in H.264 or H.265, to the gallery. It goes on while you use another app; a notification shows how far it is and says when it is done. While it works, its frames appear
  square by square, with the frame, the speed, the bit rate and more beside it.
- **Utilities**: cut the silences out, from the long ones down to pauses of a tenth of a second, save a picture, step frame by frame, scopes for light and colors, guides for thirds and
  for what the apps cover, and more.
- 54 themes in six families, most of them from [Core Theme](https://github.com/DeuzivanViana/core-theme), or dark and light as the phone. The app itself can be limited to 60 frames a second, to spare the battery. The timeline shows a section for each kind of track; a tap on its name hides or
  silences it. The preview uses small copies of large videos and adapts to the speed of the phone; the export
  always reads the originals.
- **Export a project** to go on with it on another device: one `.kortavo` file holds the timeline, the settings of the project and every video, photo
  and sound in it. The import button at the top of the first page of the other device goes on from there.
- **Storage**, in the settings of the first page: what each project takes, and a button for the copies that can go.
- Every change can be undone, and projects save themselves.

## Use it

1. Tap the round **+**, choose a format or *As the first video*, then **Add media**.
2. Tap a clip to work on it: the tools below change with what is selected. With nothing selected, they add things.
3. Drag the timeline to move through the movie, pinch it to zoom. Hold a clip to move it.
   The line in the middle is the playhead. A tap on its head leaves a red mark, for a beat or anything else; another tap takes it away.
   The arrows beside *Play* go to the start and end of the clip, then from cut to cut. Hold one to go to the end of the movie.
4. On the picture, drag what is selected, pinch it to size and turn it. With a keyframe set (the diamond beside *Play*), each
   change becomes another keyframe.
5. **Points**, for a text or a shape: tap a point on the picture and drag it, or swipe on the pad below for small steps. Two
   fingers enlarge the picture. A box drawn around points selects them all.
6. **Copy look** on a clip, then **Paste look** on another, or on several that *Select* picked: a list asks which parts.
7. **Export**. The first time, Android asks whether Kortavo may show notifications; without them the export goes on all the same.

### Captions that write themselves

**Captions**, **Auto captions**. The first time it asks for a speech model: tap one and it is downloaded. *Base* is good in
English; *Small* is needed for Portuguese and most other languages and takes longer. After that no network is needed, and the sound never leaves the phone.
It listens to the videos and to the audio layers. When those are only music, turn **Listen to audio layers too** off, or mute that layer.

Voice-over needs the microphone, which the exported app may ask for. Inside NativeForge it only works when NativeForge itself
has that permission.

## Build it

### On the phone, with NativeForge

1. On the first screen of NativeForge choose **Clone** and give `https://github.com/DeuzivanViana/Kortavo`.
2. **Run** builds and starts it. The libraries it needs come with NativeForge and are listed in `nativeforge.json`.
   It takes a NativeForge newer than 0.17.0: that one does not have the libraries `whisper` and `android-bridge` 1.4 yet.
3. **Export** makes an APK that installs like any other app.

**Run tests (CTest)** checks everything but the drawing and the codecs. On a computer and on GitHub the drawing is checked too.

### With Android Studio or Gradle

The repository is an Android Studio project, in the format that NativeForge exports. Open the folder and press **Run**, or in a terminal
with JDK 17 or newer and the Android SDK (`ANDROID_HOME` set, its licenses accepted):

```bash
./gradlew assembleRelease    # APKs in app/build/outputs/apk/release/
./gradlew bundleRelease      # app bundle for Google Play
```

There is one APK each for arm64-v8a, armeabi-v7a and x86_64, and `universal` with all three. The first build needs the internet: Gradle
installs the NDK and CMake, and CMake downloads the libraries NativeForge uses and checks their SHA-256.

Android updates an app only with one signed by the same key. The release key is in the secrets of the repository, so the APKs that GitHub
builds have it. On a computer they are signed with its debug key, unless a `keystore.properties` in the root, which Git ignores, names
another with `storeFile`, `storePassword`, `keyAlias` and `keyPassword`.

### On GitHub

Every commit and pull request gets its APKs: open its run under
[Actions](https://github.com/DeuzivanViana/Kortavo/actions/workflows/apk.yml) and download one below *Artifacts*. They are signed with the key in the
secrets `RELEASE_KEYSTORE_BASE64`, `RELEASE_KEYSTORE_PASSWORD`, `RELEASE_KEY_ALIAS` and `RELEASE_KEY_PASSWORD`. Without them the
run fails, except in pull requests: those from forks get a debug key, and the app before it has to be uninstalled first.

A tag, such as `v0.1.0`, publishes its APKs under [Releases](https://github.com/DeuzivanViana/Kortavo/releases).

Every pull request also has its tests run, those of the drawing included:
[Tests](https://github.com/DeuzivanViana/Kortavo/actions/workflows/tests.yml).

### On a computer, without Android

For work on the interface and for the tests, on Linux. It needs CMake 3.22, a C++20 compiler, SDL3, SDL3_image, SDL3_ttf, nlohmann-json,
EGL and OpenGL ES; the programs `ffmpeg` and `ffprobe` do the work of the codecs. The first time,
CMake downloads [whisper.cpp](https://github.com/ggml-org/whisper.cpp), which writes the captions, unless it is installed;
`-DKORTAVO_DOWNLOAD_WHISPER=OFF` builds without it.

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build
./build/main
```

## Where to go on

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) says how it is built and which file a new feature goes in.
[docs/CAPTIONS.md](docs/CAPTIONS.md) says how captions are made from speech, and how to plug in another recognizer.

| Folder | What is in it |
| --- | --- |
| `app/src/main/cpp/src/` | the program: sixteen layers, each a library that may only use the ones below it |
| `app/src/main/cpp/tests/` | tests of the layers, and of the whole program by what is written on its screen |
| `app/` | the Android app around it: id, version, permissions, icon |
| `nativeforge/` | gives Gradle's build the libraries and flags of NativeForge |
| `tools/` | the script that packs the model that finds people |
| `runtime/` | the activities that run the program, from NativeForge ([zlib license](runtime/LICENSE)) |
| `docs/` | how it is built, and the screenshots |

## License

[GPL-3.0](LICENSE). Kortavo uses [SDL3](https://github.com/libsdl-org/SDL), [SDL3_image](https://github.com/libsdl-org/SDL_image) and
[SDL3_ttf](https://github.com/libsdl-org/SDL_ttf) (zlib), [nlohmann-json](https://github.com/nlohmann/json) (MIT),
[whisper.cpp](https://github.com/ggml-org/whisper.cpp) (MIT) and
[android-bridge](https://github.com/DeuzivanViana/NativeForge/tree/main/packages/android-bridge) (zlib). People are found by the model of
[Robust Video Matting](https://github.com/PeterL1n/RobustVideoMatting) (GPL-3.0), which `tools/pack_person_model.py` made smaller, and
voices by that of [Silero VAD](https://github.com/snakers4/silero-vad) (MIT, Copyright (c) 2020-present Silero Team).

The first nine screenshots come from a phone, some with previews blacked out. The others come from the computer build at the size of a
phone, with photos that are free to use: the mountain at night by Ian Beckley ([Pexels license](https://www.pexels.com/license/)), the pier
by Paul Carmona (CC0), and the valley by Aniket Deole and the ferns by Nick Cooper ([Unsplash license](https://unsplash.com/license)).
