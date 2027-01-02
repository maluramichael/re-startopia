# Everything but main(), so that the tests link the code the game runs.
add_library(startopia_app STATIC options.cpp films.cpp station_play.cpp station_overlay.cpp station_input.cpp station_sound.cpp autopilot.cpp autopilot_war.cpp showcase.cpp start_log.cpp startup.cpp)
target_include_directories(startopia_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(startopia_app PUBLIC startopia_engine)
target_compile_definitions(startopia_app PRIVATE STARTOPIA_VERSION="${STARTOPIA_VERSION}")
re_reserve_windows_names(startopia_app)

add_executable(startopia main.cpp)
target_link_libraries(startopia PRIVATE startopia_app)
if(WIN32)
  target_sources(startopia PRIVATE startopia.rc)
  set_target_properties(startopia PROPERTIES WIN32_EXECUTABLE ON LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
endif()
re_reserve_windows_names(startopia)
