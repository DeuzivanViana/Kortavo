# An APK for every commit

**Why.** To try each change on a phone without compiling on it. The APK must work like the one NativeForge's **Export** makes there.

**Goals.** Every push to a branch, every pull request and a button on GitHub build one signed APK that can be downloaded from the run.
**Not goals.** Releases, Google Play bundles, running the tests of `tests/`, an app of our own around the program.
**Would be a failure.** An APK that is built differently from NativeForge's, or a second copy of name, version or permissions.

## Approaches

1. **NativeForge's own export code, run on GitHub's Linux (chosen).** Its build, packaging and signing are plain Kotlin behind
   interfaces, and its libraries for Android are in its repository. Only the compiler has to be exchanged: the NDK's instead of Termux's.
2. An Android project of our own with Gradle. Independent, but it repeats NativeForge's app shell and would drift away from it.
3. NativeForge in an emulator. The real thing, but slow, fragile, and only for x86_64.

## Decided

- The workflow pins one commit of NativeForge, so a change there cannot break Kortavo. It must have `whisper` and `android-bridge` 1.4.
- Name, version, permissions and packages are read from `nativeforge.json`.
- One APK for arm64-v8a and armeabi-v7a, unless `export.abis` names others.
- It is signed with the `RELEASE_*` secrets, named as in NativeForge. Without them (also in pull requests from forks) a key is made
  for that one build: the APK installs, but cannot update another one.
- Pushed to `main` directly, without a pull request.

## Left to the builder

A small Kotlin program in `tools/apk` that wires NativeForge's modules. It refuses a project with an icon of its own, which
NativeForge draws with Android's classes, instead of leaving the icon out silently.
