# studio_ui: Qt Widgets presentation. Codec work lives in studio_media and GPU work in
# studio_render; the UI only drives them.
qt_add_library(studio_ui STATIC
  include/studio/ui/Dialogs.h
  include/studio/ui/MainWindow.h
  include/studio/ui/Panels.h
  include/studio/ui/Preferences.h
  include/studio/ui/PlaybackController.h
  include/studio/ui/Preview.h
  include/studio/ui/Theme.h
  include/studio/ui/TimelineView.h
  include/studio/ui/TimelineViewport.h
  src/Dialogs.cpp
  src/MainWindow.cpp
  src/Panels.cpp
  src/Preferences.cpp
  src/PlaybackController.cpp
  src/Preview.cpp
  src/Theme.cpp
  src/TimelineView.cpp
)
add_library(studio::ui ALIAS studio_ui)

target_include_directories(studio_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(studio_ui
  PUBLIC studio::editor studio::media studio::playback Qt6::Widgets
  PRIVATE studio::render studio_build_flags
)
