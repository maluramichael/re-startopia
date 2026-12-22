#include <windows.h>

#include <cstdlib>

#include "platform/files.h"

namespace startopia {

std::string exe_folder() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    const std::string path = buf;
    return path.substr(0, path.find_last_of("\\/") + 1);
}

bool path_exists(const std::string& path) {
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string user_folder() {
    const char* base = std::getenv("APPDATA");
    if (!base) return "";
    const std::string folder = std::string(base) + "\\re-startopia";
    CreateDirectoryA(folder.c_str(), nullptr);
    return folder + "\\";
}

void show_error(const char* text) {
    MessageBoxA(nullptr, text, "RE Startopia", MB_ICONERROR);
}

}  // namespace startopia
