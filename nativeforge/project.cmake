# Written by NativeForge from the project's settings (nativeforge.json).
# Change it freely: nothing writes it again.

# How the program runs: CONSOLE, SDL2, SDL3 or NATIVE_ACTIVITY.
set(NF_RUNTIME "SDL3")
# BUILTIN (every source below NF_SOURCE_DIR is compiled), CMAKE, MAKE, NINJA or MESON.
set(NF_BUILD_SYSTEM "CMAKE")
set(NF_SOURCE_DIR "${NF_PROJECT_DIR}/src")
# The target whose program the app starts, for CMake and Meson. Empty: the only one there is.
set(NF_TARGET "main")
# The project's own flags (Build settings).
set(NF_COMPILER_FLAGS)
set(NF_LINKER_FLAGS)

# The project's libraries: the archives that NativeForge installs, checked by their SHA-256.
set(NF_PACKAGE_URLS "https://raw.githubusercontent.com/DeuzivanViana/NativeForge/ae34e82043d05d5b63fbc8ffa1d63587385a1754/app/bundled-packages" "https://raw.githubusercontent.com/DeuzivanViana/NativeForge/v0.17.0/app/bundled-packages" "https://raw.githubusercontent.com/DeuzivanViana/NativeForge/main/app/bundled-packages")
nf_package(sdl3 # 3.4.22
  AARCH64 "aarch64/sdl3-3.4.22.tar.xz" c375b3bb1186900f741bf7cd023a5c9c9a9a88a8af4df31bac51455cb7cfb808
  ARM "arm/sdl3-3.4.22.tar.xz" 4e0356b5e8a628c3822a82ffbcff5dd9cff39d7252e5eae39207fd3f408db04c
  X86_64 "x86_64/sdl3-3.4.22.tar.xz" 1ce7a579e452dc80eeee50839e84ba1b3b25ed2919d7643bfa9b52b5a17a1e27
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "SDL3"
  RUNTIME "lib/libSDL3.so"
)
nf_package(sdl3-image # 3.4.10
  AARCH64 "aarch64/sdl3-image-3.4.10.tar.xz" a74ea729c493ed6bc4d44371387f7451d0ec3b47ec70f3ac5a4571ef8efb516b
  ARM "arm/sdl3-image-3.4.10.tar.xz" 2a3d209fd821225853515810a2b2de2e6597b9c6e65300a0f83ca27d3305aaea
  X86_64 "x86_64/sdl3-image-3.4.10.tar.xz" be0e3f88481b7a2defc947e015bf4826a82f3ff66de5a76a792c7f459854786f
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "SDL3_image"
  RUNTIME "lib/libSDL3_image.so"
)
nf_package(sdl3-ttf # 3.2.2
  AARCH64 "aarch64/sdl3-ttf-3.2.2.tar.xz" 248c2a83ba25c0f6b786b18922253a013f2e2a76ad4f6f5a0166ed96bb5044ab
  ARM "arm/sdl3-ttf-3.2.2.tar.xz" 195fbb4911b91889d76604a79597daff396e0c953b9d923ef456ebffc415ebba
  X86_64 "x86_64/sdl3-ttf-3.2.2.tar.xz" c23fdb2a4fd70e92abbdb82b42f26b102d76ca53d4bf3915103df4fb9f4689b1
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "SDL3_ttf"
  RUNTIME "lib/libSDL3_ttf.so"
)
nf_package(nlohmann-json # 3.12.0
  ALL "all/nlohmann-json-3.12.0.tar.xz" 0c4fa90e52118e3b7c83977de80891d8db9a0df9fe9e8af6a4a7458c77b688f4
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
)
nf_package(opengles # ndk-r27c
  AARCH64 "aarch64/opengles-ndk-r27c.tar.xz" af5e89db385d34d47d33d1975070d745477cd261c56696fb44172bc46ebefe91
  ARM "arm/opengles-ndk-r27c.tar.xz" af5e89db385d34d47d33d1975070d745477cd261c56696fb44172bc46ebefe91
  X86_64 "x86_64/opengles-ndk-r27c.tar.xz" af5e89db385d34d47d33d1975070d745477cd261c56696fb44172bc46ebefe91
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "EGL" "GLESv3" "GLESv2" "android" "log" "m"
)
nf_package(android-bridge # 1.4.0
  AARCH64 "aarch64/android-bridge-1.4.0.tar.xz" e1f7fc799c940fa6fdc51fdf7b697eb4d7592bd778db2c9d769605db28af35c4
  ARM "arm/android-bridge-1.4.0.tar.xz" 5a4587ddb76f8cca4ba6bebf60591c17d966544f4b0ee997af8de5e0489fa345
  X86_64 "x86_64/android-bridge-1.4.0.tar.xz" f6c67c2b44f80aaa2de9379bfb242bb5199d379e900556f8ffca72bb26cc204b
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "nfandroid"
  RUNTIME "lib/libnfandroid.so"
)
nf_package(whisper # 1.9.6
  AARCH64 "aarch64/whisper-1.9.6.tar.xz" dde1c8b17a7f585e0c20062b1cecae098aca27c731aab7ab5bb0a1a7689ee1b2
  ARM "arm/whisper-1.9.6.tar.xz" 4e148b65f5e3c026eb9738182a27cfb2e394fa7d82ab8736b195d59e8816eb0f
  X86_64 "x86_64/whisper-1.9.6.tar.xz" 5f9f7a21d55a552a0b92f2c4abf2d4a26db6cd2fc64912e9133e6f0d7ba30c20
  INCLUDE_DIRS "include"
  LIB_DIRS "lib"
  LINK "whisper" "log" "dl" "m"
)

# CMake variables of the project (Build settings); they win over NativeForge's.
macro(nf_project_options)
endmacro()
