#include <mach-o/dyld.h>
#include <sys/stat.h>

#include <climits>
#include <cstdint>
#include <cstdlib>

#include <re/sdl/window.h>

#include "platform/files.h"

namespace startopia {

std::string exe_folder() {
    char buf[PATH_MAX] = {};
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return "./";
    const std::string path = buf;
    return path.substr(0, path.find_last_of('/') + 1);
}

bool path_exists(const std::string& path) {
    struct stat found;
    return ::stat(path.c_str(), &found) == 0;
}

std::string user_folder() {
    const char* home = std::getenv("HOME");
    if (!home) return "";
    const std::string folder = std::string(home) + "/Library/Application Support/re-startopia";
    ::mkdir(folder.c_str(), 0755);
    return folder + "/";
}

void show_error(const char* text) {
    re::sdl::show_error_box("RE Startopia", text);
}

}  // namespace startopia
