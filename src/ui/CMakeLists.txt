# studio_ui: Qt Widgets presentation. No codec or capture work here.
qt_add_library(studio_ui STATIC
  include/studio/ui/Dialogs.h
  include/studio/ui/MainWindow.h
  include/studio/ui/Panels.h
  include/studio/ui/Preferences.h
  include/studio/ui/Theme.h
  include/studio/ui/TimelineView.h
  include/studio/ui/TimelineViewport.h
  src/Dialogs.cpp
  src/MainWindow.cpp
  src/Panels.cpp
  src/Preferences.cpp
  src/Theme.cpp
  src/TimelineView.cpp
)
add_library(studio::ui ALIAS studio_ui)

target_include_directories(studio_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(studio_ui
  PUBLIC studio::editor Qt6::Widgets
  PRIVATE studio::media studio_build_flags
)
