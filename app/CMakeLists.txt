add_executable(startopia WIN32 main.cpp options.cpp station_play.cpp autopilot.cpp startopia.rc)
target_link_libraries(startopia PRIVATE startopia_engine)
set_target_properties(startopia PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
