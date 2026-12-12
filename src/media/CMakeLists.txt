# studio_media: FFmpeg-backed probe, decode and encode. No Qt.
# The only target that includes FFmpeg headers; FFmpeg types stay out of public headers.
find_package(FFMPEG REQUIRED)  # vcpkg's FindFFMPEG wrapper (share/ffmpeg)

add_library(studio_media STATIC
  include/studio/media/AsyncFrameReader.h
  include/studio/media/FfmpegBuildInfo.h
  include/studio/media/FfmpegLog.h
  include/studio/media/MediaInfo.h
  include/studio/media/Readers.h
  include/studio/media/TestPattern.h
  src/AsyncFrameReader.cpp
  src/Ffmpeg.h
  src/Ffmpeg.cpp
  src/FfmpegBuildInfo.cpp
  src/FfmpegLog.cpp
  src/Probe.cpp
  src/Readers.cpp
  src/StreamDecoder.h
  src/StreamDecoder.cpp
  src/TestPattern.cpp
)
add_library(studio::media ALIAS studio_media)

target_include_directories(studio_media PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# SYSTEM: FFmpeg's own headers are not held to our /W4.
target_include_directories(studio_media SYSTEM PRIVATE ${FFMPEG_INCLUDE_DIRS})
target_link_directories(studio_media PUBLIC ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(studio_media
  PUBLIC studio::core
  PRIVATE studio_build_flags ${FFMPEG_LIBRARIES}
)
