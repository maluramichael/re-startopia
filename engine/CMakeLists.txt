add_library(startopia_engine STATIC
  core/bytes.cpp
  formats/bink.cpp
  formats/dds.cpp
  formats/pose.cpp
  formats/ssm.cpp
  formats/text.cpp
  formats/tfa.cpp
  formats/tga.cpp
  gfx/bmp.cpp
  gfx/gdi_renderer.cpp
  gfx/canvas.cpp
  gfx/frame.cpp
  gfx/layout.cpp
  gfx/raster.cpp
  platform/audio.cpp
  platform/pacer.cpp
  menu/backdrop.cpp
  menu/credits.cpp
  menu/front_end.cpp
  menu/internal_menu.cpp
  menu/opening.cpp
  menu/own_text.cpp
  platform/settings.cpp
  world/camera.cpp
  world/cargo.cpp
  world/class_data.cpp
  world/beam.cpp
  world/computer.cpp
  world/contagion.cpp
  world/disco.cpp
  world/cv.cpp
  world/disasters.cpp
  world/effects.cpp
  world/exterior.cpp
  world/floor.cpp
  world/land.cpp
  world/hand.cpp
  world/holosuite.cpp
  world/orophux.cpp
  world/casino.cpp
  world/room_way.cpp
  world/hand_panels.cpp
  world/hand_plan.cpp
  world/hand_windows.cpp
  world/projection.cpp
  world/mission.cpp
  world/mission_run.cpp
  world/sandbox.cpp
  world/panel.cpp
  world/peeps.cpp
  world/roster.cpp
  world/save.cpp
  world/script.cpp
  world/recycler.cpp
  world/scuzzers.cpp
  world/plants.cpp
  world/price.cpp
  world/biodeck.cpp
  world/security.cpp
  world/combat.cpp
  world/war.cpp
  world/soundscape.cpp
  world/research.cpp
  world/sickbay.cpp
  world/station.cpp
  world/station_ghost.cpp
  world/station_holo.cpp
  world/station_orophux.cpp
  world/station_casino.cpp
  world/station_mesh.cpp
  world/station_poses.cpp
  world/station_rooms.cpp
  world/temple.cpp
  world/bar.cpp
  world/gallery.cpp
  world/vendor.cpp
  world/world.cpp)
target_include_directories(startopia_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(startopia_engine PUBLIC anvil::core)
# One implementation of the platform parts per system.
if(WIN32)
  target_sources(startopia_engine PRIVATE gfx/d3d9_renderer.cpp platform/files_win32.cpp platform/window.cpp)
  target_link_libraries(startopia_engine PUBLIC gdi32 shell32 user32 winmm)
else()
  target_sources(startopia_engine PRIVATE gfx/d3d9_none.cpp platform/files_posix.cpp platform/window_sdl.cpp)
  target_link_libraries(startopia_engine PUBLIC anvil::sdl)
endif()
