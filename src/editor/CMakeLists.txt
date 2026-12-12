# studio_editor: editing session state, undo/redo orchestration, selection.
# Uses QtCore (signals) but no widgets.
qt_add_library(studio_editor STATIC
  include/studio/editor/EditorSession.h
  src/EditorSession.cpp
)
add_library(studio::editor ALIAS studio_editor)

target_include_directories(studio_editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(studio_editor
  PUBLIC studio::core Qt6::Core
  PRIVATE studio_build_flags
)
