# Whether a folder holds a StarTopia: the setup and the launcher ask the same way.
add_library(startopia_setup_check STATIC game_check.cpp)
target_include_directories(startopia_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT WIN32)
  return()  # macOS and Linux need only the check of the game folder, for the launcher
endif()
target_link_libraries(startopia_setup_check PUBLIC advapi32)

# re-startopia-setup.exe (docs/installer.md): carries startopia.exe, the launcher, LICENSE, NOTICE and the licence of
# the launcher's fonts as RCDATA, no
# game files. The ids are those of resource.h.
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc"
     CONTENT "2000 RCDATA \"$<TARGET_FILE:startopia>\"\n2001 RCDATA \"$<TARGET_FILE:startopia_launcher>\"\n2002 RCDATA \"${PROJECT_SOURCE_DIR}/LICENSE\"\n2003 RCDATA \"${PROJECT_SOURCE_DIR}/NOTICE\"\n2004 RCDATA \"${anvil_SOURCE_DIR}/third_party/archivo/OFL.txt\"\n")
# Ninja (tools/check.py) does not see that rc.exe reads the programs and would keep old ones in the setup; MSBuild
# tracks the files by itself.
if(CMAKE_GENERATOR STREQUAL "Ninja")
  set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/payload-${CMAKE_BUILD_TYPE}.rc" PROPERTIES OBJECT_DEPENDS
    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/startopia.exe;${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/re-startopia-launcher.exe")
endif()
# The .rc already holds the manifest; as a source Ninja (tools/check.py) would embed it a second time (CVT1100).
set_source_files_properties(setup.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(startopia_setup WIN32 setup.cpp setup.rc resource.h setup.manifest winui.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
add_dependencies(startopia_setup startopia startopia_launcher)
set_target_properties(startopia_setup PROPERTIES OUTPUT_NAME re-startopia-setup
  LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO")
target_compile_definitions(startopia_setup PRIVATE STARTOPIA_VERSION="${STARTOPIA_VERSION}")
target_link_libraries(startopia_setup PRIVATE startopia_setup_check startopia_engine advapi32 shell32 ole32)
