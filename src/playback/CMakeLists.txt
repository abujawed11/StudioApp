# studio_playback: A/V playback engine (audio-clock master, bounded decode-ahead). No Qt.
add_library(studio_playback STATIC
  include/studio/playback/PlaybackEngine.h
  src/PlaybackEngine.cpp
)
add_library(studio::playback ALIAS studio_playback)

target_include_directories(studio_playback PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(studio_playback
  PUBLIC studio::media studio::audio
  PRIVATE studio_build_flags
)
