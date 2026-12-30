add_executable(startopia_test bar_test.cpp disco_test.cpp room_loop_test.cpp bink_test.cpp camera_test.cpp credits_test.cpp formats_test.cpp front_end_test.cpp temple_test.cpp gallery_test.cpp tfa_test.cpp gfx_test.cpp language_test.cpp station_test.cpp world_test.cpp mission_test.cpp sandbox_test.cpp disasters_test.cpp security_test.cpp combat_test.cpp war_test.cpp research_test.cpp roster_test.cpp tutorial_test.cpp
  soundscape_test.cpp land_test.cpp plants_test.cpp internal_menu_test.cpp pacer_test.cpp
  display_test.cpp launcher_test.cpp ../app/station_play.cpp ../app/options.cpp ../app/films.cpp)
target_link_libraries(startopia_test PRIVATE startopia_engine)
# The screenshot case plays the station as the program does.
target_include_directories(startopia_test PRIVATE ${CMAKE_SOURCE_DIR}/app)
# <game folder>/app/startopia.exe marks an installation; without it the data cases are skipped.
re_test_main(startopia_test STARTOPIA app/startopia.exe)
# The -shot and launcher cases start the programs that lie next to the test.
target_link_libraries(startopia_test PRIVATE startopia_launcher_model startopia_setup_check)
add_dependencies(startopia_test startopia startopia_launcher)
target_compile_definitions(startopia_test PRIVATE STARTOPIA_APP="$<TARGET_FILE:startopia>"
  STARTOPIA_LAUNCHER="$<TARGET_FILE:startopia_launcher>" STARTOPIA_SOURCE="${CMAKE_SOURCE_DIR}")
if(WIN32)
  target_sources(startopia_test PRIVATE setup_test.cpp)
  set_target_properties(startopia_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
  add_dependencies(startopia_test startopia_setup)
  target_compile_definitions(startopia_test PRIVATE STARTOPIA_SETUP="$<TARGET_FILE:startopia_setup>")
  target_link_libraries(startopia_test PRIVATE shell32)
else()
  target_sources(startopia_test PRIVATE window_sdl_test.cpp)
endif()
re_reserve_windows_names(startopia_test)
