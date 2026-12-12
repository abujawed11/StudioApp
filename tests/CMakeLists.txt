find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(studio_core_tests
  unit/core/command_test.cpp
  unit/core/foundation_test.cpp
  unit/core/rational_test.cpp
  unit/core/time_test.cpp
  unit/core/timecode_test.cpp
)
target_link_libraries(studio_core_tests PRIVATE
  studio::core
  studio_build_flags
  GTest::gtest
  GTest::gtest_main
)

# PRE_TEST: discover at ctest time, after vcpkg has copied gtest DLLs next to
# the executable, instead of running the binary as a post-build step.
gtest_discover_tests(studio_core_tests DISCOVERY_MODE PRE_TEST)

# Media tests generate their fixtures at run time (writeTestPattern) in a temp folder.
add_executable(studio_media_tests
  unit/media/decode_test.cpp
  unit/media/media_test.cpp
)
target_link_libraries(studio_media_tests PRIVATE
  studio::media
  studio_build_flags
  GTest::gtest
  GTest::gtest_main
)
gtest_discover_tests(studio_media_tests DISCOVERY_MODE PRE_TEST)

# Renderer tests draw offscreen with D3D11 (hardware, or WARP if no GPU device can be created).
add_executable(studio_render_tests
  unit/render/render_test.cpp
)
target_link_libraries(studio_render_tests PRIVATE
  studio::render
  studio_build_flags
  GTest::gtest
  GTest::gtest_main
)
gtest_discover_tests(studio_render_tests DISCOVERY_MODE PRE_TEST)

# Playback tests: a fake sink drives the clock; one test uses the real default audio
# device (plays silence; skipped when there is no output device).
add_executable(studio_playback_tests
  unit/playback/playback_test.cpp
)
target_link_libraries(studio_playback_tests PRIVATE
  studio::playback
  studio_build_flags
  GTest::gtest
  GTest::gtest_main
)
gtest_discover_tests(studio_playback_tests DISCOVERY_MODE PRE_TEST)

if(STUDIOAPP_BUILD_APP)
  # Qt Test suite for the editor session and widgets. Shows real windows briefly.
  function(studio_add_qt_test name)
    qt_add_executable(${name} ${ARGN} ${STUDIOAPP_MANIFEST})
    target_link_libraries(${name} PRIVATE studio_build_flags Qt6::Test)
    add_custom_command(TARGET ${name} POST_BUILD
      COMMAND Qt6::windeployqt --verbose 0 --no-translations --no-compiler-runtime
              --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw
              --no-quick-import --no-ffmpeg "$<TARGET_FILE:${name}>"
      COMMENT "windeployqt: deploying Qt runtime for ${name}"
      VERBATIM
    )
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  studio_add_qt_test(studio_ui_tests ui/ui_test.cpp)
  target_link_libraries(studio_ui_tests PRIVATE studio::ui)

  studio_add_qt_test(studio_logging_tests ui/logging_test.cpp)
  target_link_libraries(studio_logging_tests PRIVATE studio::logging)
endif()
