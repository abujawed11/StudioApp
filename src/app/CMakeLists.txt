qt_add_executable(StudioApp WIN32
  main.cpp
  ${STUDIOAPP_MANIFEST}
)
target_compile_definitions(StudioApp PRIVATE STUDIOAPP_VERSION="${PROJECT_VERSION}")
target_link_libraries(StudioApp PRIVATE
  studio::ui
  studio::logging
  studio::media
  studio_build_flags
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
