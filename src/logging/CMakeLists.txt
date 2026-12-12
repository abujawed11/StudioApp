# studio_logging: spdlog setup and Qt message routing. Only this target links spdlog.
find_package(spdlog CONFIG REQUIRED)

add_library(studio_logging STATIC
  include/studio/logging/Logging.h
  src/Logging.cpp
)
add_library(studio::logging ALIAS studio_logging)

target_include_directories(studio_logging PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(studio_logging
  PUBLIC studio::core Qt6::Core
  PRIVATE spdlog::spdlog studio_build_flags
)
