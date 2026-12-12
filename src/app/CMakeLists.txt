find_package(Qt6 6.12 COMPONENTS Widgets)

if(NOT Qt6_FOUND)
  message(FATAL_ERROR
    "Qt 6.12 (Widgets, MSVC x64 kit) was not found.\n"
    "Install it with the official Qt Online Installer and set the environment variable\n"
    "  Qt6_ROOT=<Qt install>/6.12.x/msvc2026_64   (or msvc2022_64)\n"
    "then restart Visual Studio. See docs/BUILD_WINDOWS.md.\n"
    "To build only the core library and tests, configure with -DSTUDIOAPP_BUILD_APP=OFF.")
endif()

qt_standard_project_setup()

qt_add_executable(StudioApp WIN32
  main.cpp
)
target_link_libraries(StudioApp PRIVATE
  studio::core
  studio_build_flags
  Qt6::Widgets
)

# Development runs: copy the matching Qt DLLs and plugins next to the exe so it
# starts from Visual Studio or Explorer without Qt on PATH. windeployqt picks
# debug or release Qt from the binary. Release packaging is handled separately
# (Phase 13: install step + windeployqt + WiX).
add_custom_command(TARGET StudioApp POST_BUILD
  COMMAND Qt6::windeployqt
          --verbose 0
          --no-translations
          --no-compiler-runtime
          --no-system-d3d-compiler
          --no-system-dxc-compiler
          --no-opengl-sw
          --no-quick-import
          --no-ffmpeg
          "$<TARGET_FILE:StudioApp>"
  COMMENT "windeployqt: deploying Qt runtime for StudioApp"
  VERBATIM
)
