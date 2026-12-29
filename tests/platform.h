// What the tests need of the system: a folder for their files, and whether Direct3D 9 is there to compare.
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <string>

#include <re/test.h>

#ifdef _WIN32
constexpr bool kHasDirect3d = true;
#else
constexpr bool kHasDirect3d = false;
#endif

// With the separator. The test frame gives every test program its own.
inline std::string temp_folder() {
#ifdef _WIN32
    char temp[MAX_PATH];
    re::test::check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    return temp;
#else
    const char* temp = std::getenv("TMPDIR");
    re::test::check(temp && *temp, "temp folder");
    return std::string(temp ? temp : ".") + "/";
#endif
}

inline std::string process_id() {
#ifdef _WIN32
    return std::to_string(GetCurrentProcessId());
#else
    return std::to_string(getpid());
#endif
}

inline void make_folder(const std::string& path) {
#ifdef _WIN32
    CreateDirectoryA(path.c_str(), nullptr);
#else
    ::mkdir(path.c_str(), 0755);
#endif
}
