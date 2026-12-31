// The few things about files and messages that each system does its own way: files_win32.cpp, files_posix.cpp.
#pragma once
#include <string>
#include <vector>

namespace startopia {

// The folder of the running program, with the separator.
std::string exe_folder();

bool path_exists(const std::string& path);

// The folder for what the game saves, with the separator: the folder "user" beside the program if there is one (the
// portable zip), else the player's own, made if it is missing. Empty: there is none.
std::string user_folder(const std::string& program = exe_folder());

// Name and version of the system, for the log.
std::string system_name();

// The names of the folders in a folder, in no order. None if it is missing.
std::vector<std::string> folders_in(const std::string& path);

// The same for the files.
std::vector<std::string> files_in(const std::string& path);

// Opens a document in the program the system has for it. false if it has none. Does nothing in background mode.
bool open_document(const std::string& path);

// Tells the player that the program ends.
void show_error(const char* text);

}  // namespace startopia
