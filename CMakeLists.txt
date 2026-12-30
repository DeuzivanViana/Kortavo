# The way in for NativeForge and for a computer. The program itself is in app/src/main/cpp, where Gradle builds it for the APK.
#   cmake -S . -B build && cmake --build build && ctest --test-dir build
cmake_minimum_required(VERSION 3.22...4.2)
project(Kortavo LANGUAGES C CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
enable_testing()
add_subdirectory(app/src/main/cpp)
