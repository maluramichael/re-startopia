#include "game_check.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace startopia {

const std::vector<std::string>& game_files() {
    static const std::vector<std::string> files = {"data/Screens/backdrop texture.tga.ddt",
                                                   "data/Screens/loading screen.tga",
                                                   "data/JohnTestFont1.tga",
                                                   "data/Avatar/avatar.SSM",
                                                   "data/sfx/music/menu.TFA",
                                                   "missions/01/mish01.txt"};
    return files;
}

std::string missing_file(const std::string& folder) {
    for (const std::string& file : game_files()) {
#ifdef _WIN32
        WIN32_FILE_ATTRIBUTE_DATA found = {};
        if (!GetFileAttributesExA((folder + "/" + file).c_str(), GetFileExInfoStandard, &found) ||
            (found.nFileSizeLow == 0 && found.nFileSizeHigh == 0))
            return file;
#else
        struct stat found = {};
        if (stat((folder + "/" + file).c_str(), &found) != 0 || found.st_size == 0) return file;
#endif
    }
    return {};
}

#ifdef _WIN32
std::string reg_get(HKEY root, const std::string& path, const char* name, REGSAM view) {
    HKEY key = nullptr;
    if (RegOpenKeyExA(root, path.c_str(), 0, KEY_READ | view, &key) != ERROR_SUCCESS) return {};
    char value[MAX_PATH] = {};
    DWORD size = sizeof(value) - 1, type = 0;
    const LONG read = RegQueryValueExA(key, name, nullptr, &type, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return read == ERROR_SUCCESS && type == REG_SZ ? value : "";
}

std::string trimmed(std::string path) {
    for (char& c : path)
        if (c == '/') c = '\\';
    while (!path.empty() && (path.back() == ' ' || path.back() == '"')) path.pop_back();
    while (!path.empty() && (path.front() == ' ' || path.front() == '"')) path.erase(0, 1);
    while (path.size() > 3 && path.back() == '\\') path.pop_back();
    return path;
}

// GOG is product 1207659100, Steam app 243040; both keep data and missions directly in the folder they register.
// ponytail: a Steam library without the uninstall entry needs "Browse"; libraryfolders.vdf if that bites.
std::string shop_game(const std::string& test_key) {
    const HKEY root = test_key.empty() ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    const std::string below = test_key.empty() ? "SOFTWARE\\" : test_key + "\\";
    const std::string folders[] = {
        // A 32-bit program reads HKLM\SOFTWARE from WOW6432Node, where GOG writes; Steam writes the 64-bit view.
        reg_get(root, below + "GOG.com\\Games\\1207659100", "path"),
        reg_get(root, below + "Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 243040", "InstallLocation",
                KEY_WOW64_64KEY)};
    for (const std::string& folder : folders)
        if (!folder.empty() && game_found(trimmed(folder))) return trimmed(folder);
    return {};
}
#else
std::string shop_game(const std::string&) {
    return {};
}
#endif

}  // namespace startopia
