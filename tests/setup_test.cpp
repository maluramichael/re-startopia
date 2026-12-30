// The setup, silently and below a test folder (/testroot): nothing appears in the user's Start menu, desktop or apps
// list, and the windows are invisible. Install, start through the installed launcher, uninstall.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

#include <re/test.h>

#include "platform/settings.h"
#include "shots.h"
#include "stand_in_game.h"

using namespace startopia;
using re::test::check;

namespace {

std::string read_all(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool exists(const std::string& path) {
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Runs a program and says its exit code; the autopilot needs about half a minute, more under AddressSanitizer.
DWORD run(const std::string& exe, const std::string& args) {
    std::string command = "\"" + exe + "\" " + args;
    STARTUPINFOA startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return STILL_ACTIVE;
    if (WaitForSingleObject(process.hProcess, 6 * 60 * 1000) != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);
    }
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    std::printf("%s %s: exit code %lu\n", exe.substr(exe.find_last_of("\\/") + 1).c_str(), args.c_str(), code);
    std::fflush(stdout);
    return code;
}

// The setup's apps entry of this test folder.
std::string apps_value(const std::string& root, const char* name) {
    const std::string path =
        "Software\\re-startopia-test\\" + std::to_string(std::hash<std::string>{}(root)) + "\\Uninstall";
    char value[MAX_PATH] = {};
    DWORD size = sizeof(value) - 1;
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    const LONG read = RegQueryValueExA(key, name, nullptr, nullptr, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return read == ERROR_SUCCESS ? value : "";
}

// An empty folder for one case. Files of an earlier run go, so a stale one cannot pass for a new one.
std::string test_folder(const char* name) {
    char temp[MAX_PATH] = {};
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string root = std::string(temp) + name;
    for (const char* file :
         {"\\app\\startopia.exe", "\\app\\re-startopia-launcher.exe", "\\app\\re-startopia-setup.exe",
          "\\app\\startopia.ini", "\\app\\startopia.log", "\\app\\LICENSE.txt", "\\app\\NOTICE.txt",
          "\\startmenu\\RE Startopia.lnk", "\\desktop\\RE Startopia.lnk"})
        DeleteFileA((root + file).c_str());
    CreateDirectoryA(root.c_str(), nullptr);
    return root;
}

// The installed copy deletes itself through a waiting cmd.
bool gone(const std::string& path) {
    for (int i = 0; i < 300 && exists(path); ++i) Sleep(100);
    return !exists(path);
}

}  // namespace

RE_TEST(setup_installs_and_removes) {
    const std::string root = test_folder("re-startopia-setup-test"), game = stand_in_game(root), app = root + "\\app",
                      test = " /testroot \"" + root + "\"";
    check(run(STARTOPIA_SETUP, "/S /game \"" + root + "\"" + test) == 3, "a folder without the game is refused");
    check(run(STARTOPIA_SETUP, "/S /game \"" + game + "\" /dir \"" + game + "\"" + test) == 1,
          "not into the game folder");
    check(!exists(game + "\\startopia.exe"), "the game folder is untouched");

    // A closing backslash, as the folder dialog gives a drive: doubled in front of the quote.
    std::string slashed = app;  // a typed folder; the copy installed there still has to find and remove itself
    for (char& c : slashed)
        if (c == '\\') c = '/';
    check(run(STARTOPIA_SETUP, "/S /desktop /dir \"" + slashed + "\" /game \"" + game + "\\\\\"" + test) == 0,
          "installed");
    check(read_all(app + "\\startopia.exe") == read_all(STARTOPIA_APP), "the engine as built");
    check(read_all(app + "\\re-startopia-launcher.exe") == read_all(STARTOPIA_LAUNCHER), "the launcher as built");
    check(read_all(app + "\\LICENSE.txt") == read_all(std::string(STARTOPIA_SOURCE) + "/LICENSE") &&
              exists(app + "\\NOTICE.txt"),
          "license and notice");
    check(load_lines(app + "\\startopia.ini") == decltype(load_lines("")){{"game", game}}, "the game folder is kept");
    check(exists(root + "\\startmenu\\RE Startopia.lnk") && exists(root + "\\desktop\\RE Startopia.lnk"), "shortcuts");
    check(apps_value(root, "InstallLocation") == app && apps_value(root, "GameDir") == game, "apps entry");
    // The window with what it finds: the folders of the installation.
    if (const char* folder = shots_folder())
        check(run(STARTOPIA_SETUP, "/shot \"" + std::string(folder) + "/setup.bmp\"" + test) == 0, "picture");

    // As Windows does from the apps list: the installed copy removes itself; the player's settings stay.
    std::ofstream(app + "\\startopia.ini", std::ios::app) << "window=borderless\n";
    check(run(app + "\\re-startopia-setup.exe", "/S /uninstall" + test) == 0, "uninstalled");
    check(gone(app + "\\re-startopia-setup.exe"), "the setup's copy");
    check(!exists(app + "\\startopia.exe") && !exists(app + "\\re-startopia-launcher.exe") &&
              !exists(app + "\\LICENSE.txt") && !exists(app + "\\NOTICE.txt"),
          "program files");
    check(!exists(root + "\\startmenu\\RE Startopia.lnk") && !exists(root + "\\desktop\\RE Startopia.lnk"),
          "shortcuts gone");
    check(apps_value(root, "InstallLocation").empty(), "apps entry gone");
    check(exists(app + "\\startopia.ini"), "settings stay");
    check(run(STARTOPIA_SETUP, "/S /uninstall" + test) == 1, "nothing left to remove");
}

// The card's acceptance: install into an empty folder, start through the launcher, reach the first mission (the
// autopilot wins it), uninstall.
RE_TEST_DATA(setup_installation_reaches_the_first_mission) {
    const std::string root = test_folder("re-startopia-setup-play"), app = root + "\\app",
                      ini = app + "\\startopia.ini", test = " /testroot \"" + root + "\"";
    DeleteFileA(ini.c_str());
    check(run(STARTOPIA_SETUP, "/S /game \"" + game_dir + "/app\"" + test) == 0, "installed");
    // The launcher takes the game folder from the ini the setup wrote.
    check(run(app + "\\re-startopia-launcher.exe", "-background -ini \"" + ini + "\" -set autopilot=1 -play") == 0,
          "mission 1 won from the installation");
    check(run(app + "\\re-startopia-setup.exe", "/S /uninstall" + test) == 0, "uninstalled");
    check(gone(app + "\\re-startopia-setup.exe") && !exists(app + "\\startopia.exe"), "removed");
}
