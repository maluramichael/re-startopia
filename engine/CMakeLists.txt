add_library(startopia_engine STATIC
  core/bytes.cpp
  formats/dds.cpp
  formats/ssm.cpp
  formats/text.cpp
  gfx/bmp.cpp
  gfx/d3d9_renderer.cpp
  gfx/gdi_renderer.cpp
  platform/window.cpp)
target_include_directories(startopia_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(startopia_engine PUBLIC anvil::core gdi32 user32)
