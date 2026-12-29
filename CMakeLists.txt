# RE Startopia engine for Windows XP and newer. Build: uv run --no-project python -I tools/build.py
# macOS and Linux: native with clang and SDL2, sh tools/build-mac.sh (docs/macos.md), sh tools/build-linux.sh
# (docs/linux.md).
# Visual Studio 2022 with toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 minimum), 32 bit, static runtime.
cmake_minimum_required(VERSION 3.20)
project(startopia VERSION 0.1.0 LANGUAGES CXX)
if(WIN32)
  enable_language(RC)
endif()

# RE_CHECK: check builds of tools/check.py (Ninja, v143, ASan or debug heap), 32 bit like the real build.
if(WIN32 AND (NOT CMAKE_SIZEOF_VOID_P EQUAL 4 OR (NOT RE_CHECK AND NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp")))
  message(FATAL_ERROR "Configure with -A Win32 -T v141_xp only (tools/build.py)")
endif()

# The number in the launcher, the setup and the apps entry (tools/build.py --version).
set(STARTOPIA_VERSION "${PROJECT_VERSION}" CACHE STRING "Version of the release")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(WIN32)
  # Static runtime: a fresh XP has no matching VC runtime.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  # /Zc:threadSafeInit-: thread-safe static initialisation needs TLS calls XP does not have.
  add_compile_options(/utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
  # MSBuild compiles the files of one target one after another without /MP; 4 is the limit of tools/build.py. Not for
  # Ninja: clang-tidy reports the switch as an error.
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    add_compile_options(/MP4)
  endif()
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
else()
  # No fused multiply-add: floating point must come out as it does under MSVC, else the simulation drifts apart.
  add_compile_options(-ffp-contract=off)
endif()

include(cmake/ReCheck.cmake)
# All programs side by side, as installed: the launcher starts the game beside it (check builds do this in ReCheck).
if(NOT RE_CHECK)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# Shared code of the re-* rebuilds, always on a fixed tag. Raise it: uv run --no-project python -I tools/anvil_bump.py
# Against a local checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<path>.
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.12.0)
set(ANVIL_BUILD_TESTS OFF)
if(NOT WIN32)
  set(ANVIL_SDL ON)
endif()
FetchContent_MakeAvailable(anvil)

# Warnings for our own code only; anvil sets its own.
if(MSVC)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX>")
else()
  add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
  # Errors with clang only, which CI and hooks use: gcc has false alarms of its own and would stop a player's build.
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Werror)
  endif()
endif()

# Errors of MSVC that clang reports only on request.
set(RE_ALLOW_INT_TO_FLOAT ON)  # many old places in arithmetic, MSVC accepts them
include(cmake/ReWarnings.cmake)

add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(launcher)
add_subdirectory(setup)  # outside Windows only the check of the game folder
add_subdirectory(tests)
