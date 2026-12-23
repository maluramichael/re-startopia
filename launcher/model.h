// What the launcher shows: one row per switch of startopia.exe and per key of startopia.ini, and how the rows become
// the ini and the command line. The window is built from this table, so every row has a control. No window here.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace startopia::launcher {

enum class Kind {
    kCheck,   // a box; the switch stands alone when it is checked
    kToggle,  // a box; the switch takes 0 or 1
    kChoice,  // one of a list; the switch takes it
    kText,    // free text; the switch takes it
    kFolder   // text with a Browse button
};

inline const char* const kTabs[] = {"Game", "Graphics", "Controls", "Developer", "Autopilot"};

struct Field {
    int tab;           // index into kTabs
    const char* id;    // key in startopia.ini and name for -set; "resolution" stands for width and height
    const char* flag;  // switch of startopia.exe; nullptr: the ini only; "": a bare argument
    Kind kind;
    bool remember;  // kept in startopia.ini, else it counts for one start
    const char* label;
    const char* fallback;
    const char* choices;  // "value=label|value=label" for kChoice; nullptr: filled when the window is built
};

const std::vector<Field>& fields();

// One value per field: the fallbacks, over them what the file says and the engine accepts. An empty path: fallbacks.
std::vector<std::string> load(const std::string& ini);

// Writes the remembered fields and keeps every other line. false if the file cannot be written.
bool save(const std::string& ini, const std::vector<std::string>& values);

// The switches for these values, to be appended to the quoted program name.
std::string arguments(const std::vector<std::string>& values);

// One argument, quoted by the rules of CommandLineToArgvW.
std::string quote(const std::string& value);

// The first file the engine needs that this folder lacks or holds empty; empty if it is an installation of StarTopia.
// Only the data counts, not startopia.exe: the engine reads none of it, so every version of it will do.
std::string missing_file(const std::string& folder);

inline bool game_found(const std::string& folder) {
    return missing_file(folder).empty();
}

// A REG_SZ value of the registry, empty if there is none. view: KEY_WOW64_64KEY for the 64-bit keys.
std::string reg_get(HKEY root, const std::string& path, const char* name, REGSAM view = 0);

// Backslashes only, without spaces, quotes and closing backslashes; "C:\" stays.
std::string trimmed(std::string path);

// The folder of an installed GOG or Steam copy that holds the game, else empty. test_key (tests): the shops' keys below
// this key of the user instead of the machine's.
std::string shop_game(const std::string& test_key = "");

}  // namespace startopia::launcher
