# What the launcher adds to the one of anvil, as a library so that tests have it.
add_library(startopia_launcher_model STATIC startopia.cpp)
target_include_directories(startopia_launcher_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(startopia_launcher_model PRIVATE STARTOPIA_VERSION="${STARTOPIA_VERSION}")
target_link_libraries(startopia_launcher_model PUBLIC anvil::launcher_ui PRIVATE startopia_engine startopia_setup_check)
anvil_embed(startopia_launcher_model startopia_title art/title.png)
anvil_embed(startopia_launcher_model startopia_icon art/icon.png)

add_executable(startopia_launcher WIN32 main.cpp launcher.rc)
set_target_properties(startopia_launcher PROPERTIES OUTPUT_NAME re-startopia-launcher)
if(WIN32)
  set_target_properties(startopia_launcher PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
endif()
target_link_libraries(startopia_launcher PRIVATE startopia_launcher_model)
