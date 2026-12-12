# studio_render: D3D11 device, picture renderer and swap chains (ADR-002). No Qt.
add_library(studio_render STATIC
  include/studio/render/Gpu.h
  include/studio/render/Renderer.h
  src/DxCommon.h
  src/Gpu.cpp
  src/Renderer.cpp
)
add_library(studio::render ALIAS studio_render)

target_include_directories(studio_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# d3dcompiler_47.dll ships with Windows 10 and 11; shaders are compiled once at startup.
target_link_libraries(studio_render
  PUBLIC studio::core
  PRIVATE studio_build_flags d3d11 dxgi d3dcompiler
)
