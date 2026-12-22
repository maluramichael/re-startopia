// re-startopia-setup.exe: installs the engine and the launcher for the signed-in user, without admin rights
// (docs/installer.md). It carries no game files; the folder of the player's StarTopia is only read.
//   re-startopia-setup                                        window
//   re-startopia-setup /S /game <folder> [/dir <folder>] [/desktop]     install without a window
//   re-startopia-setup /S /uninstall
//   /testroot <folder>   program, Start menu, desktop and apps entry below the folder and a test key (tests)
//   /shot <file.bmp>     the window outside every screen, written as a picture
// Exit codes: 0 ok, 1 error, 3 no StarTopia in the folder. Log: %TEMP%\re-startopia-setup.log.
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#include <cstdio>
#include <string>
#include <vector>

#include <re/background.h>

#include "model.h"
#include "platform/settings.h"
#include "resource.h"
#include "winui.h"

namespace startopia::setup {
namespace {

using launcher::game_found;
using launcher::missing_file;
using launcher::quote;

const char kTitle[] = "RE Startopia Setup";
const char kAppsKey[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\re-startopia";
const char kTestKey[] = "Software\\re-startopia-test";
const char kEngine[] = "startopia.exe";
const char kLauncher[] = "re-startopia-launcher.exe";
const char kSetup[] = "re-startopia-setup.exe";
const char kLink[] = "\\RE Startopia.lnk";

// Where an installation goes: the user's own places, or everything below /testroot.
struct Places {
    std::string test_root, key, start_menu, desktop, default_dir;
};

Places g_places;

void note(const std::string& line) {
    char temp[MAX_PATH] = {};
    if (!GetTempPathA(MAX_PATH, temp)) return;
    FILE* log = std::fopen((std::string(temp) + "re-startopia-setup.log").c_str(), "a");
    if (!log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(log, "%04u-%02u-%02u %02u:%02u:%02u %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                 line.c_str());
    std::fclose(log);
}

std::string shell_folder(int csidl) {
    char path[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathA(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, path))) return {};
    return path;
}

bool exists(const std::string& path) {
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Backslashes only (the running copy compares its own path), without spaces, quotes and closing backslashes; "C:\"
// stays.
std::string trimmed(std::string path) {
    for (char& c : path)
        if (c == '/') c = '\\';
    while (!path.empty() && (path.back() == ' ' || path.back() == '"')) path.pop_back();
    while (!path.empty() && (path.front() == ' ' || path.front() == '"')) path.erase(0, 1);
    while (path.size() > 3 && path.back() == '\\') path.pop_back();
    return path;
}

// A relative folder would depend on where the setup was started from.
bool full_path(const std::string& path) {
    if (path.size() < 3) return false;
    return (path[1] == ':' && (path[2] == '\\' || path[2] == '/')) || (path[0] == '\\' && path[1] == '\\');
}

Places places(const std::string& test_root) {
    Places p;
    p.test_root = test_root;
    if (test_root.empty()) {
        p.key = kAppsKey;
        p.start_menu = shell_folder(CSIDL_PROGRAMS);
        p.desktop = shell_folder(CSIDL_DESKTOPDIRECTORY);
        const std::string local = shell_folder(CSIDL_LOCAL_APPDATA);
        // Empty if Windows names no folder: never install relative to the drive's root.
        if (!local.empty()) p.default_dir = local + "\\Programs\\re-startopia";
    } else {
        p.key = std::string(kTestKey) + "\\Uninstall";
        p.start_menu = test_root + "\\startmenu";
        p.desktop = test_root + "\\desktop";
        p.default_dir = test_root + "\\app";
    }
    return p;
}

std::string reg_get(HKEY root, const std::string& path, const char* name, REGSAM view = 0) {
    HKEY key = nullptr;
    if (RegOpenKeyExA(root, path.c_str(), 0, KEY_READ | view, &key) != ERROR_SUCCESS) return {};
    char value[MAX_PATH] = {};
    DWORD size = sizeof(value) - 1, type = 0;
    const LONG read = RegQueryValueExA(key, name, nullptr, &type, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return read == ERROR_SUCCESS && type == REG_SZ ? value : "";
}

std::string registered(const char* name) {
    return reg_get(HKEY_CURRENT_USER, g_places.key, name);
}

// Where the last installation lies, else the default.
std::string install_folder() {
    const std::string dir = registered("InstallLocation");
    return dir.empty() ? g_places.default_dir : dir;
}

// The player's choice of the last time (launcher or setup), then GOG (product 1207659100), then Steam (app 243040,
// which registers in the 64-bit view). Empty if none of them holds the game.
std::string find_game() {
    std::string chosen;
    for (const auto& line : load_lines(install_folder() + "\\startopia.ini"))
        if (line.first == "game") chosen = line.second;
    const std::string candidates[] = {
        chosen, registered("GameDir"),
        // A 32-bit program reads HKLM\SOFTWARE from WOW6432Node, where GOG writes.
        reg_get(HKEY_LOCAL_MACHINE, "SOFTWARE\\GOG.com\\Games\\1207659100", "path"),
        reg_get(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 243040",
                "InstallLocation", KEY_WOW64_64KEY)};
    for (const std::string& folder : candidates)
        if (!folder.empty() && game_found(trimmed(folder))) return trimmed(folder);
    return {};
}

bool write_payload(const std::string& path, int id) {
    const HRSRC resource = FindResourceA(nullptr, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10));  // RT_RCDATA
    const HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = resource ? SizeofResource(nullptr, resource) : 0;
    if (!data || !size) return false;
    const HANDLE file =
        CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, data, size, &written, nullptr) && written == size;
    CloseHandle(file);
    return ok;
}

bool make_link(const std::string& link, const std::string& target, const std::string& workdir) {
    IShellLinkA* shortcut = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkA,
                                reinterpret_cast<void**>(&shortcut))))
        return false;
    shortcut->SetPath(target.c_str());
    shortcut->SetWorkingDirectory(workdir.c_str());  // the game writes startopia.log there
    shortcut->SetDescription("StarTopia with the RE Startopia engine");
    IPersistFile* file = nullptr;
    wchar_t wide[MAX_PATH] = {};
    const bool ok = MultiByteToWideChar(CP_ACP, 0, link.c_str(), -1, wide, MAX_PATH) &&
                    SUCCEEDED(shortcut->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) &&
                    SUCCEEDED(file->Save(wide, TRUE));
    if (file) file->Release();
    shortcut->Release();
    return ok;
}

void reg_set(HKEY key, const char* name, const std::string& value) {
    RegSetValueExA(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   static_cast<DWORD>(value.size()) + 1);
}

void reg_set(HKEY key, const char* name, DWORD value) {
    RegSetValueExA(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

std::string self_path() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    return path;
}

// Installs for the game folder into dir; the reason of a failure in error.
bool install(const std::string& game, const std::string& dir, bool desktop, std::string& error) {
    if (!full_path(dir)) {
        error = "Choose a full folder path for the installation, for example C:\\Games\\re-startopia.";
        return false;
    }
    // The original's startopia.exe would be overwritten.
    if (exists(dir + "\\data")) {
        error = "Choose another folder: " + dir + " holds game data. RE Startopia does not go into StarTopia itself.";
        return false;
    }
    note("install to " + dir + ", game " + game);
    SHCreateDirectoryExA(nullptr, dir.c_str(), nullptr);
    const struct {
        const char* name;
        int id;
    } files[] = {
        {kEngine, IDR_ENGINE}, {kLauncher, IDR_LAUNCHER}, {"LICENSE.txt", IDR_LICENSE}, {"NOTICE.txt", IDR_NOTICE}};
    for (const auto& file : files)
        if (!write_payload(dir + "\\" + file.name, file.id)) {
            error = "Could not write " + dir + "\\" + file.name + ". Is RE Startopia still running?";
            return false;
        }
    const std::string setup = dir + "\\" + kSetup, launcher = dir + "\\" + kLauncher;
    if (lstrcmpiA(self_path().c_str(), setup.c_str()) != 0 && !CopyFileA(self_path().c_str(), setup.c_str(), FALSE)) {
        error = "Could not write " + setup + ".";
        return false;
    }
    if (!save_lines(dir + "\\startopia.ini", {{"game", game}})) {
        error = "Could not write " + dir + "\\startopia.ini.";
        return false;
    }
    SHCreateDirectoryExA(nullptr, g_places.start_menu.c_str(), nullptr);
    if (!make_link(g_places.start_menu + kLink, launcher, dir)) {
        error = "Could not create the Start menu shortcut.";
        return false;
    }
    if (desktop) {
        SHCreateDirectoryExA(nullptr, g_places.desktop.c_str(), nullptr);
        if (!make_link(g_places.desktop + kLink, launcher, dir)) {
            error = "Could not create the desktop shortcut.";
            return false;
        }
    }
    HKEY key = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, g_places.key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        error = "Could not write the apps entry.";
        return false;
    }
    const std::string root = g_places.test_root.empty() ? "" : " /testroot " + quote(g_places.test_root);
    reg_set(key, "DisplayName", "RE Startopia");
    reg_set(key, "DisplayVersion", STARTOPIA_VERSION);
    reg_set(key, "Publisher", "re-startopia");
    reg_set(key, "DisplayIcon", launcher);
    reg_set(key, "InstallLocation", dir);
    reg_set(key, "GameDir", game);
    reg_set(key, "UninstallString", "\"" + setup + "\" /uninstall" + root);
    reg_set(key, "QuietUninstallString", "\"" + setup + "\" /S /uninstall" + root);
    reg_set(key, "NoModify", 1);
    reg_set(key, "NoRepair", 1);
    RegCloseKey(key);
    note("installed");
    return true;
}

// Removes program, shortcuts and apps entry; startopia.ini and saves stay. pending: the setup that is running from the
// installation folder, to be deleted by remove_own_copy as the last thing the program does.
bool uninstall(std::string& error, std::string& pending) {
    const std::string dir = registered("InstallLocation");
    if (!full_path(dir)) {
        error = "RE Startopia is not installed for this user.";
        return false;
    }
    note("uninstall from " + dir);
    for (const char* name : {kEngine, kLauncher}) {
        const std::string exe = dir + "\\" + name;
        if (exists(exe) && !DeleteFileA(exe.c_str())) {
            error = "Could not remove " + exe + ". Is RE Startopia still running? Close it and try again.";
            return false;
        }
    }
    for (const char* name : {"LICENSE.txt", "NOTICE.txt", "startopia.log"}) DeleteFileA((dir + "\\" + name).c_str());
    DeleteFileA((g_places.start_menu + kLink).c_str());
    DeleteFileA((g_places.desktop + kLink).c_str());
    RegDeleteKeyA(HKEY_CURRENT_USER, g_places.key.c_str());
    if (!g_places.test_root.empty()) {
        RegDeleteKeyA(HKEY_CURRENT_USER, kTestKey);
        RemoveDirectoryA(g_places.start_menu.c_str());
        RemoveDirectoryA(g_places.desktop.c_str());
    }
    const std::string setup = dir + "\\" + kSetup;
    if (lstrcmpiA(self_path().c_str(), setup.c_str()) == 0) {
        pending = dir;
    } else {
        DeleteFileA(setup.c_str());
        RemoveDirectoryA(dir.c_str());  // only if nothing of the player is left in it
    }
    note("uninstalled");
    return true;
}

// A running exe cannot delete itself: a hidden cmd tries until this program has ended (about 10 minutes at most), then
// removes the folder if it is empty.
void remove_own_copy(const std::string& dir) {
    const std::string file = dir + "\\" + kSetup;
    std::string line = "cmd.exe /c for /l %i in (1,1,600) do (ping -n 2 127.0.0.1 >nul & del /f /q \"" + file +
                       "\" >nul 2>&1 & if not exist \"" + file + "\" (rd \"" + dir + "\" >nul 2>&1 & exit))";
    char temp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, temp);  // as cmd's own folder it must not be the one to remove
    STARTUPINFOA startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, temp, &startup,
                        &process))
        return;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

std::string field(HWND dialog, int id) {
    char text[MAX_PATH] = {};
    GetDlgItemTextA(dialog, id, text, MAX_PATH);
    return trimmed(text);
}

void refresh(HWND dialog) {
    const std::string game = field(dialog, IDC_GAME);
    const std::string missing = game.empty() ? "" : missing_file(game);
    const std::string status = game.empty() ? "Choose the folder of your StarTopia installation."
                               : missing.empty()
                                   ? "StarTopia found. Ready to install."
                                   : "No StarTopia in this folder (" + missing +
                                         " is missing). Choose the folder that holds " + "data, missions and text.";
    SetDlgItemTextA(dialog, IDC_STATUS, status.c_str());
    EnableWindow(GetDlgItem(dialog, IDOK), !game.empty() && missing.empty());
    EnableWindow(GetDlgItem(dialog, IDC_UNINSTALL), !registered("InstallLocation").empty());
}

void on_install(HWND dialog) {
    const std::string game = field(dialog, IDC_GAME), dir = field(dialog, IDC_DIR);
    if (!game_found(game)) return;
    std::string error;
    if (!install(game, dir, IsDlgButtonChecked(dialog, IDC_DESKTOP) == BST_CHECKED, error)) {
        note("error: " + error);
        MessageBoxA(dialog, error.c_str(), kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    refresh(dialog);
    if (MessageBoxA(dialog,
                    "RE Startopia " STARTOPIA_VERSION
                    " is installed. Start it from the Start menu or the desktop shortcut.\n\nStart it now?",
                    kTitle, MB_YESNO | MB_ICONINFORMATION) == IDYES) {
        ShellExecuteA(dialog, nullptr, (dir + "\\" + kLauncher).c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
        EndDialog(dialog, 0);
    }
}

// false if nothing was removed. The message comes before remove_own_copy, so that the wait does not run while it
// stands.
bool on_uninstall(HWND dialog) {
    const std::string question = "Remove RE Startopia? Your settings in " + install_folder() +
                                 " and your profiles and saved games are kept.\n\nStarTopia itself is not touched.";
    if (MessageBoxA(dialog, question.c_str(), kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    std::string error, pending;
    if (!uninstall(error, pending)) {
        note("error: " + error);
        MessageBoxA(dialog, error.c_str(), kTitle, MB_OK | MB_ICONERROR);
        return false;
    }
    MessageBoxA(dialog, "RE Startopia has been removed.", kTitle, MB_OK | MB_ICONINFORMATION);
    if (!pending.empty()) remove_own_copy(pending);
    return true;
}

INT_PTR CALLBACK procedure(HWND dialog, UINT message, WPARAM wp, LPARAM) {
    if (message == WM_INITDIALOG) {
        SendMessageA(dialog, WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(LoadIconA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1))));
        SetWindowTextA(dialog, "RE Startopia " STARTOPIA_VERSION " Setup");
        SetDlgItemTextA(dialog, IDC_GAME, find_game().c_str());
        SetDlgItemTextA(dialog, IDC_DIR, install_folder().c_str());
        CheckDlgButton(dialog, IDC_DESKTOP, BST_CHECKED);
        refresh(dialog);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    std::string chosen;
    switch (LOWORD(wp)) {
        case IDC_GAME:
            if (HIWORD(wp) == EN_CHANGE) refresh(dialog);
            break;
        case IDC_BROWSE:
            if (pick_folder(dialog, "The folder of your StarTopia installation", chosen))
                SetDlgItemTextA(dialog, IDC_GAME, chosen.c_str());
            break;
        case IDC_DIRBROWSE:
            if (pick_folder(dialog, "The folder to install RE Startopia to", chosen))
                SetDlgItemTextA(dialog, IDC_DIR, chosen.c_str());
            break;
        case IDOK:
            on_install(dialog);
            break;
        case IDC_UNINSTALL:
            if (on_uninstall(dialog)) EndDialog(dialog, 0);
            break;
        case IDCANCEL:
            EndDialog(dialog, 0);
            break;
        default:
            return FALSE;
    }
    return TRUE;
}

// The window outside every screen, as a picture.
int shoot(HINSTANCE instance, const std::string& path) {
    const HWND dialog = CreateDialogParamA(instance, MAKEINTRESOURCEA(IDD_SETUP), nullptr, procedure, 0);
    if (!dialog) return 1;
    SetWindowPos(dialog, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    UpdateWindow(dialog);
    const bool ok = write_window_picture(dialog, path);
    DestroyWindow(dialog);
    return ok ? 0 : 1;
}

struct Command {
    std::string game, dir, test_root, shot;
    bool silent = false, desktop = false, remove = false;
};

Command read_command(int argc, char** argv) {
    Command c;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (lstrcmpiA(a, "/S") == 0)
            c.silent = true;
        else if (lstrcmpiA(a, "/uninstall") == 0)
            c.remove = true;
        else if (lstrcmpiA(a, "/desktop") == 0)
            c.desktop = true;
        else if (lstrcmpiA(a, "/game") == 0 && more)
            c.game = trimmed(argv[++i]);
        else if (lstrcmpiA(a, "/dir") == 0 && more)
            c.dir = trimmed(argv[++i]);
        else if (lstrcmpiA(a, "/testroot") == 0 && more)
            c.test_root = trimmed(argv[++i]);
        else if (lstrcmpiA(a, "/shot") == 0 && more)
            c.shot = argv[++i];
    }
    return c;
}

int run_silent(const Command& c) {
    std::string error, pending;
    if (c.remove) {
        if (!uninstall(error, pending)) return note("error: " + error), 1;
        if (!pending.empty()) remove_own_copy(pending);
        return 0;
    }
    const std::string missing = missing_file(c.game);
    if (c.game.empty() || !missing.empty()) return note("no StarTopia in \"" + c.game + "\": " + missing), 3;
    if (!install(c.game, c.dir.empty() ? install_folder() : c.dir, c.desktop, error)) return note("error: " + error), 1;
    return 0;
}

int run(HINSTANCE instance) {
    const Command c = read_command(__argc, __argv);
    // A test root that is not a full path would end up anywhere.
    if (!c.test_root.empty() && !full_path(c.test_root)) return 1;
    g_places = places(c.test_root);
    note("re-startopia-setup " STARTOPIA_VERSION);
    CoInitialize(nullptr);
    int code = 0;
    if (c.silent)
        code = run_silent(c);
    else if (!c.shot.empty())
        code = shoot(instance, c.shot);
    else if (c.remove)
        on_uninstall(nullptr);
    else
        DialogBoxParamA(instance, MAKEINTRESOURCEA(IDD_SETUP), nullptr, procedure, 0);
    CoUninitialize();
    note("end, code " + std::to_string(code));
    return code;
}

}  // namespace
}  // namespace startopia::setup

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    return startopia::setup::run(instance);
}
