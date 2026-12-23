# Chanticleer: top-level build.
# Builds the core library (no UI), the standalone app and the VST3 plugin, and the tests.

cmake_minimum_required(VERSION 3.25)

# Static MSVC runtime (CLAUDE.md rule 5): the .exe must not need the Visual C++
# redistributable on another laptop. Must be set before project().
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Chanticleer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Chanticleer builds for 64-bit Windows only (use the x64 platform).")
endif()

# JUCE 8 is downloaded once, when the build is first set up (not by the app at run time).
# Pinned to an exact release so every build uses the same code.
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.18-security
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

enable_testing()

add_subdirectory(core)
add_subdirectory(kit-factory)
add_subdirectory(app)
add_subdirectory(tests)
