cmake_minimum_required(VERSION 3.25)

# Edit-and-Continue debug info for MSVC Debug builds (kept from the VS template).
if(POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
      "$<IF:$<CXX_COMPILER_ID:MSVC>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

project(StudioApp VERSION 0.1.0 LANGUAGES CXX)

option(STUDIOAPP_BUILD_APP   "Build the Qt desktop application" ON)
option(STUDIOAPP_BUILD_TESTS "Build unit tests (needs GoogleTest from vcpkg)" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# One CRT for everything: dynamic (/MD, /MDd). Matches the official Qt MSVC
# binaries and vcpkg's x64-windows triplet. See docs/DECISIONS.md ADR-007.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Warning/conformance flags for our own targets only (not third-party code).
add_library(studio_build_flags INTERFACE)
if(MSVC)
  target_compile_options(studio_build_flags INTERFACE
    /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor)
  target_compile_definitions(studio_build_flags INTERFACE
    NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()

add_subdirectory(src/core)
add_subdirectory(src/media)
add_subdirectory(src/render)
add_subdirectory(src/audio)
add_subdirectory(src/playback)

if(STUDIOAPP_BUILD_APP)
  find_package(Qt6 6.12 COMPONENTS Core Gui Widgets Test)
  if(NOT Qt6_FOUND)
    message(FATAL_ERROR
      "Qt 6.12 (Core, Gui, Widgets, Test; MSVC x64 kit) was not found.\n"
      "Install it with the official Qt Online Installer and set the environment variable\n"
      "  Qt6_ROOT=<Qt install>/6.12.x/msvc2022_64\n"
      "then restart Visual Studio. See docs/BUILD_WINDOWS.md.\n"
      "To build only the core library and tests, configure with -DSTUDIOAPP_BUILD_APP=OFF.")
  endif()
  qt_standard_project_setup()

  # Process manifest (UTF-8 code page, long paths) for every executable (ADR-009).
  set(STUDIOAPP_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/StudioApp.manifest")

  add_subdirectory(src/logging)
  add_subdirectory(src/editor)
  add_subdirectory(src/ui)
  add_subdirectory(src/app)
endif()

if(STUDIOAPP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
