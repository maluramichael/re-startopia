add_executable(startopia_test camera_test.cpp formats_test.cpp front_end_test.cpp tfa_test.cpp gfx_test.cpp station_test.cpp world_test.cpp mission_test.cpp
  display_test.cpp ../app/station_play.cpp)
target_link_libraries(startopia_test PRIVATE startopia_engine)
# The screenshot case plays the station as the program does.
target_include_directories(startopia_test PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_target_properties(startopia_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
# <game folder>/app/startopia.exe marks an installation; without it the data cases are skipped.
re_test_main(startopia_test STARTOPIA app/startopia.exe)
# The -shot case starts the program that lies next to the test.
add_dependencies(startopia_test startopia)
target_compile_definitions(startopia_test PRIVATE STARTOPIA_APP="$<TARGET_FILE:startopia>")
