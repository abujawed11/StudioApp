# studio_core: portable domain code (time, IDs, errors, edit model).
# Must not depend on Qt widgets, capture devices or codec handles.
add_library(studio_core STATIC
  src/Command.cpp
  src/Id.cpp
  src/Markers.cpp
  src/Rational.cpp
  src/Result.cpp
  src/Time.cpp
  src/Timecode.cpp
)
add_library(studio::core ALIAS studio_core)

target_include_directories(studio_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(studio_core PRIVATE studio_build_flags)
