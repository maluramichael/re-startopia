#ifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <SDL.h>
#endif
#include <dirent.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <climits>
#include <cstdint>
#include <cstdlib>
#include <thread>

#include <re/background.h>
#include <re/ci_path.h>
#include <re/sdl/window.h>

#include "platform/files.h"

extern char** environ;

namespace startopia {

std::string exe_folder() {
    char buf[PATH_MAX] = {};
#ifdef __APPLE__
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return "./";
#else
    if (readlink("/proc/self/exe", buf, sizeof(buf) - 1) <= 0) return "./";
#endif
    const std::string path = buf;
    return path.substr(0, path.find_last_of('/') + 1);
}

bool path_exists(const std::string& path) {
    struct stat found;
    return ::stat(re::ci_path(path).c_str(), &found) == 0;
}

std::string user_folder(const std::string& program) {
    if (path_exists(program + "user/")) return program + "user/";
#ifndef __APPLE__
    // $XDG_DATA_HOME or ~/.local/share, made with all folders above it.
    char* found = SDL_GetPrefPath(nullptr, "re-startopia");
    const std::string pref = found ? found : "";
    SDL_free(found);
    return pref;
#else
    const char* home = std::getenv("HOME");
    if (!home) return "";
    const std::string folder = std::string(home) + "/Library/Application Support/re-startopia";
    ::mkdir(folder.c_str(), 0755);
    return folder + "/";
#endif
}

std::string system_name() {
    utsname found = {};
    if (::uname(&found) != 0) return "unknown";
    return std::string(found.sysname) + " " + found.release + " " + found.machine;
}

namespace {

std::vector<std::string> entries_in(const std::string& path, bool folders) {
    std::vector<std::string> out;
    const std::string real = re::ci_path(path);
    DIR* folder = ::opendir(real.c_str());
    if (!folder) return out;
    while (const dirent* entry = ::readdir(folder)) {
        struct stat found;
        const std::string name = entry->d_name;
        if (name[0] != '.' && ::stat((real + "/" + name).c_str(), &found) == 0 && S_ISDIR(found.st_mode) == folders)
            out.push_back(name);
    }
    ::closedir(folder);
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
#ifdef __APPLE__
    std::string program = "/usr/bin/open", file = path;
#else
    std::string program = "/usr/bin/xdg-open", file = path;
#endif
    char* arguments[] = {&program[0], &file[0], nullptr};
    pid_t child = 0;
    if (::posix_spawn(&child, program.c_str(), nullptr, nullptr, arguments, environ) != 0) return false;
#ifdef __APPLE__
    // It hands the file over and ends at once.
    int status = 0;
    return ::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#else
    // Without a desktop service xdg-open stays until the viewer is closed: the game must not wait for that.
    std::thread([child] { ::waitpid(child, nullptr, 0); }).detach();
    return true;
#endif
}

void show_error(const char* text) {
    re::sdl::show_error_box("RE Startopia", text);
}

}  // namespace startopia
