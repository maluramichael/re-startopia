// The few things about files and messages that each system does its own way: files_win32.cpp, files_posix.cpp.
#pragma once
#include <string>

namespace startopia {

// The folder of the running program, with the separator.
std::string exe_folder();

bool path_exists(const std::string& path);

// The player's own folder for what the game saves, with the separator; made if it is missing. Empty: there is none.
std::string user_folder();

// Tells the player that the program ends.
void show_error(const char* text);

}  // namespace startopia
