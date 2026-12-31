# Kortavo. Each folder of src/ is a library that links only the ones it may use, and a test checks that its files include
# no other (see tests/layering_test.cpp and docs/ARCHITECTURE.md).
#
# Gradle builds it for the APK (app/build.gradle.kts). NativeForge and desktop Linux, where the programs ffmpeg and ffprobe do
# the work of Android's codecs, come in through the CMakeLists.txt at the top of the repository.
cmake_minimum_required(VERSION 3.22...4.2)
project(Kortavo LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# No C++20 modules here: looking for them would run another tool on every file.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(Threads REQUIRED)
if(NATIVEFORGE)
    # NativeForge passes the libraries chosen in More › Libraries.
    add_library(kortavo_libraries INTERFACE)
    target_link_libraries(kortavo_libraries INTERFACE ${NATIVEFORGE_LIBRARIES})
    set(WHISPER kortavo_libraries)
    set(JSON kortavo_libraries)
    set(SCREEN kortavo_libraries)
else()
    find_package(nlohmann_json REQUIRED CONFIG)
    find_package(SDL3 REQUIRED CONFIG)
    find_package(SDL3_ttf REQUIRED CONFIG)
    find_package(SDL3_image REQUIRED CONFIG)
    find_package(whisper QUIET CONFIG)
    set(WHISPER whisper)
    set(JSON nlohmann_json::nlohmann_json)
    set(SCREEN SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf SDL3::SDL3)
endif()

# kortavo_layer(<name> [<library>...]): the sources of src/<name>, allowed to use the given libraries.
function(kortavo_layer name)
    file(GLOB sources CONFIGURE_DEPENDS src/${name}/*.cpp)
    add_library(kortavo_${name} STATIC ${sources})
    target_include_directories(kortavo_${name} PUBLIC src)
    target_link_libraries(kortavo_${name} PUBLIC ${ARGN})
    # Optimized in debug builds too: mixing sound and drawing text cannot wait.
    target_compile_options(kortavo_${name} PRIVATE -Wall -Wextra -O2)
endfunction()

kortavo_layer(base Threads::Threads)
kortavo_layer(timeline kortavo_base)
kortavo_layer(edit kortavo_timeline)
kortavo_layer(captions kortavo_edit)
kortavo_layer(model kortavo_base ${JSON})
kortavo_layer(media kortavo_timeline kortavo_model)
kortavo_layer(audio kortavo_media)
kortavo_layer(render kortavo_captions kortavo_media)
kortavo_layer(vision kortavo_base)
kortavo_layer(storage kortavo_timeline ${JSON})
kortavo_layer(engine kortavo_audio kortavo_render kortavo_vision)
kortavo_layer(studio kortavo_engine kortavo_storage)
kortavo_layer(ui kortavo_studio)
# Captions written from what is said. Without whisper.cpp everything else works the same.
# NativeForge gives the file of a library, not its name.
if(whisper_FOUND OR NATIVEFORGE_LIBRARIES MATCHES "whisper")
    kortavo_layer(speech kortavo_captions ${WHISPER})
endif()
if(NATIVEFORGE OR ANDROID)
    kortavo_layer(gl kortavo_render GLESv3)
    kortavo_layer(platform kortavo_ui kortavo_gl ${SCREEN} EGL mediandk android log)
else()
    kortavo_layer(gl kortavo_render GLESv2)
    kortavo_layer(platform kortavo_ui kortavo_gl ${SCREEN} EGL)
endif()

# The fonts are put into the program by src/platform/own_fonts.cpp.
file(GLOB fonts CONFIGURE_DEPENDS fonts/*.ttf)
set_source_files_properties(src/platform/own_fonts.cpp PROPERTIES COMPILE_DEFINITIONS "KORTAVO_FONTS=\"${CMAKE_CURRENT_SOURCE_DIR}/fonts\"" OBJECT_DEPENDS "${fonts}")

# So is the model that finds people, by src/vision/own_model.cpp. A picture takes it billions of multiplications.
set(person_model "${CMAKE_CURRENT_SOURCE_DIR}/models/person.bin")
set_source_files_properties(src/vision/own_model.cpp PROPERTIES COMPILE_DEFINITIONS "KORTAVO_PERSON_MODEL=\"${person_model}\"" OBJECT_DEPENDS "${person_model}")
target_compile_options(kortavo_vision PRIVATE -O3)

# NativeForge runs the target named "main".
if(NATIVEFORGE OR ANDROID)
    # On Android, graphical programs are shared libraries loaded by an activity.
    add_library(main SHARED src/main.cpp)
else()
    add_executable(main src/main.cpp)
endif()
target_link_libraries(main PRIVATE kortavo_platform)
if(TARGET kortavo_speech)
    target_link_libraries(main PRIVATE kortavo_speech)
    target_compile_definitions(main PRIVATE KORTAVO_SPEECH)
endif()

# Everything but the drawing itself and the codecs, checked in the terminal: "Run tests (CTest)" in NativeForge.
enable_testing()
file(GLOB test_sources CONFIGURE_DEPENDS tests/*.cpp)
add_executable(kortavo_tests ${test_sources})
target_include_directories(kortavo_tests PRIVATE tests)
target_compile_definitions(kortavo_tests PRIVATE KORTAVO_SOURCES="${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(kortavo_tests PRIVATE kortavo_ui)
add_test(NAME kortavo_tests COMMAND kortavo_tests)
