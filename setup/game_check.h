// Whether a folder holds a StarTopia and where a shop put one: the launcher and the setup ask the same way. Paths in
// the ANSI code page of Windows, as the engine opens them.
#pragma once
#ifdef _WIN32
#include <windows.h>
#endif

#include <string>
#include <vector>

namespace startopia {

// The files without which the engine cannot reach a mission.
const std::vector<std::string>& game_files();

// The first of them that is missing or empty, else empty.
std::string missing_file(const std::string& folder);

inline bool game_found(const std::string& folder) {
    return missing_file(folder).empty();
}

// A GOG or Steam copy that holds the game, else empty. The apps entries are read from HKLM, with a test key from
// HKCU below that key.
std::string shop_game(const std::string& test_key = std::string());

#ifdef _WIN32
// A string value of the registry, empty if it is missing. view: KEY_WOW64_64KEY for the 64-bit entries.
std::string reg_get(HKEY root, const std::string& path, const char* name, REGSAM view = 0);
#endif

// A folder as typed: no quotes or blanks around it and no slash at the end.
std::string trimmed(std::string path);

}  // namespace startopia
