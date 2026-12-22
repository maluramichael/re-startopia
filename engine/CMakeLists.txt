add_library(startopia_engine STATIC
  core/bytes.cpp
  formats/dds.cpp
  formats/pose.cpp
  formats/ssm.cpp
  formats/text.cpp
  formats/tfa.cpp
  formats/tga.cpp
  gfx/bmp.cpp
  gfx/d3d9_renderer.cpp
  gfx/gdi_renderer.cpp
  gfx/canvas.cpp
  gfx/frame.cpp
  gfx/layout.cpp
  gfx/raster.cpp
  menu/backdrop.cpp
  menu/front_end.cpp
  platform/audio.cpp
  platform/settings.cpp
  platform/window.cpp
  world/camera.cpp
  world/class_data.cpp
  world/effects.cpp
  world/exterior.cpp
  world/floor.cpp
  world/hand.cpp
  world/projection.cpp
  world/mission.cpp
  world/mission_run.cpp
  world/panel.cpp
  world/peeps.cpp
  world/script.cpp
  world/scuzzers.cpp
  world/station.cpp
  world/world.cpp)
target_include_directories(startopia_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(startopia_engine PUBLIC anvil::core gdi32 user32 winmm)
