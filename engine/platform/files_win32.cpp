#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include <re/background.h>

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

std::string user_folder(const std::string& program) {
    if (path_exists(program + "user\\")) return program + "user\\";
    const char* base = std::getenv("APPDATA");
    if (!base) return "";
    const std::string folder = std::string(base) + "\\re-startopia";
    CreateDirectoryA(folder.c_str(), nullptr);
    return folder + "\\";
}

std::string system_name() {
    // GetVersionEx tells a program without a manifest for it that everything newer is Windows 8.
    using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    const auto get = reinterpret_cast<GetVersion>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW version = {};
    version.dwOSVersionInfoSize = sizeof(version);
    if (!get || get(&version) != 0) return "Windows";
    return "Windows " + std::to_string(version.dwMajorVersion) + "." + std::to_string(version.dwMinorVersion) + "." +
           std::to_string(version.dwBuildNumber);
}

namespace {

std::vector<std::string> entries_in(const std::string& path, bool folders) {
    std::vector<std::string> out;
    WIN32_FIND_DATAA found = {};
    const HANDLE search = FindFirstFileA((path + "/*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return out;
    do {
        if (((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == folders && found.cFileName[0] != '.')
            out.emplace_back(found.cFileName);
    } while (FindNextFileA(search, &found));
    FindClose(search);
    return out;
}

}  // namespace

std::vector<std::string> folders_in(const std::string& path) {
    return entries_in(path, true);
}

std::vector<std::string> files_in(const std::string& path) {
    return entries_in(path, false);
}

bool open_document(const std::string& path) {
    if (re::background_mode("STARTOPIA_BACKGROUND")) return true;
    // The shell takes only whole paths with its own separator.
    char full[MAX_PATH] = {};
    const DWORD length = GetFullPathNameA(path.c_str(), MAX_PATH, full, nullptr);
    if (length == 0 || length >= MAX_PATH) return false;
    std::replace(full, full + length, '/', '\\');
    return reinterpret_cast<intptr_t>(ShellExecuteA(nullptr, "open", full, nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

void show_error(const char* text) {
    MessageBoxA(nullptr, text, "RE Startopia", MB_ICONERROR);
}

}  // namespace startopia
