# studio_audio: audio output (WASAPI shared mode) and the playback master clock. No Qt.
add_library(studio_audio STATIC
  include/studio/audio/AudioOutput.h
  include/studio/audio/SampleRing.h
  src/SilentClock.cpp
  src/WasapiOutput.cpp
)
add_library(studio::audio ALIAS studio_audio)

target_include_directories(studio_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# ole32: COM; avrt: MMCSS thread priority for the audio thread.
target_link_libraries(studio_audio
  PUBLIC studio::core
  PRIVATE studio_build_flags ole32 avrt
)
