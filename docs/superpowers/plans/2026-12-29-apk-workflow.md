# APK workflow implementation plan

> Carried out task by task in one session (superpowers:executing-plans).

**Goal:** an installable APK for every push and pull request, made by NativeForge's own export code.
**Architecture:** `tools/apk` is a Gradle build that includes a checkout of NativeForge and gives its use cases an NDK toolchain and
the libraries of that checkout. The workflow checks both repositories out, runs it, and uploads the APK.
**Tech stack:** Kotlin 2.2 / JDK 17 (NativeForge's catalog), NDK 27.2.12479018, CMake, Ninja, GitHub Actions.
**Spec:** [2026-12-29-apk-workflow-design.md](../specs/2026-12-29-apk-workflow-design.md)

## Review focus

- No secrets, or a fork: the build ends with an APK signed by a key of its own.
- A secret pasted with line breaks: still read. A half-filled set of secrets: a clear error.
- An unknown name in `export.abis`: a clear error.
- An APK for phones with 16 KB pages: every library aligned.
- Two ABIs in one run: neither reuses the other's build folder.

### Task 1: the toolchain and the libraries

Files: `tools/apk/{settings,build}.gradle.kts`, `NdkToolchain.kt`, `BundledLibraries.kt`, and a test of each.

- [x] Tests: compilers and flags for each ABI (`--target=aarch64-linux-android24`, 16 KB pages), `libc++_shared.so` of the right
      folder (`arm-linux-androideabi` for armeabi-v7a), missing tools named; an `asset:` address read from the checkout, others refused
- [x] `class NdkToolchain(ndk: File, override val abi: Abi, tools: HostTools) : Toolchain`
- [x] `class BundledLibraries(folder: File) : HttpClient`

### Task 2: signing and the APK

Files: `SigningKeys.kt`, `ApkBuild.kt`, `Main.kt`, `SigningKeysTest.kt`, `ApkBuildTest.kt`.

- [x] Tests: the three signing cases above; ABIs of the settings, their default, an unknown one
- [x] `object SigningKeys { fun from(environment: Map<String, String>): SigningKey }`
- [x] `class ApkBuild` builds the program for each ABI with `BuildProjectUseCase` and packs them with `ApkExporter`
- [x] Run it here; check the APK with `apksigner`, `aapt2` and `zipalign`

### Task 3: the workflow

Files: `.github/workflows/apk.yml`, `README.md`, `docs/ARCHITECTURE.md`.

- [x] Push, pull request, button; tests of the tool, APK, check, upload
- [ ] Push to `main` and look at the run and its APK
