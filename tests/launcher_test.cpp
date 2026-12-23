// The launcher: every switch and every ini key has a control, its command line is what the engine reads, and the window
// writes startopia.ini and starts the game. Windows are invisible (background), the player's ini is never touched.
#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include <re/test.h>

#include "model.h"
#include "options.h"
#include "platform/settings.h"
#include "stand_in_game.h"

using namespace startopia;
using re::test::check;

namespace {

std::string temp_file(const std::string& name) {
    char temp[MAX_PATH];
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string path = temp + name;
    DeleteFileA(path.c_str());
    return path;
}

std::string read_text(const std::string& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

size_t index_of(const std::string& id) {
    for (size_t i = 0; i < launcher::fields().size(); ++i)
        if (id == launcher::fields()[i].id) return i;
    check(false, "no field " + id);
    return 0;
}

// The arguments the engine gets for these values, split as Windows splits them and read by the engine's parser.
Options engine_reads(const std::vector<std::string>& values) {
    const std::string line = "startopia.exe" + launcher::arguments(values);
    const std::wstring wide(line.begin(), line.end());  // the test's values are ASCII
    int count = 0;
    wchar_t** split = CommandLineToArgvW(wide.c_str(), &count);
    check(split != nullptr, "command line split");
    std::vector<std::string> args;
    for (int i = 0; split && i < count; ++i) {
        const std::wstring arg = split[i];
        std::string narrow;
        for (const wchar_t c : arg) narrow += static_cast<char>(c);
        args.push_back(narrow);
    }
    LocalFree(static_cast<void*>(split));
    std::vector<const char*> argv;
    argv.reserve(args.size());
    for (const std::string& a : args) argv.push_back(a.c_str());
    return parse(static_cast<int>(argv.size()), argv.data());
}

// Runs the launcher and says its exit code; the limit is as generous as for the engine (gfx_test.cpp).
DWORD run_launcher(const std::string& args, const char* cwd = nullptr) {
    std::string command = std::string("\"") + STARTOPIA_LAUNCHER + "\" " + args;
    STARTUPINFOA startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, cwd, &startup, &process))
        return STILL_ACTIVE;
    if (WaitForSingleObject(process.hProcess, 6 * 60 * 1000) != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);
    }
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    std::printf("launcher: exit code %lu\n", code);
    return code;
}

struct Search {
    DWORD process;
    HWND window;
};

}  // namespace

RE_TEST(launcher_has_a_control_for_every_switch_and_setting) {
    const std::string parser = read_text(std::string(STARTOPIA_SOURCE) + "/app/options.cpp");
    const std::regex comparison("a == \"(-[a-z][a-z-]*)\"");
    std::set<std::string> switches, offered;
    for (std::sregex_iterator it(parser.begin(), parser.end(), comparison), end; it != end; ++it)
        switches.insert((*it)[1]);
    std::set<std::string> ids, one_time;
    for (const launcher::Field& field : launcher::fields()) {
        check(ids.insert(field.id).second, std::string("one field ") + field.id);
        if (field.flag && field.flag[0]) offered.insert(field.flag);
        if (!field.remember) one_time.insert(field.id);
    }
    check(switches.size() >= 15, "the parser's switches found");
    for (const std::string& s : switches) check(offered.count(s) == 1, "the launcher offers " + s);
    for (const std::string& s : offered) check(switches.count(s) == 1, "the engine knows " + s);
    for (const auto& entry : entries(Settings())) {
        const std::string id = entry.first == "width" || entry.first == "height" ? "resolution" : entry.first;
        check(ids.count(id) == 1, "the launcher has the setting " + entry.first);
    }
    check(one_time == std::set<std::string>{"station", "outside", "pause", "texture", "shot", "quit", "background",
                                            "playintro", "credits", "autopilot", "showcase", "showcase_window",
                                            "showcase_speed", "showcase_sound", "showcase_hold", "showcase_record"},
          "only these count for one start");
}

RE_TEST(launcher_command_line_is_read_by_the_engine) {
    std::vector<std::string> values = launcher::load("");
    const auto set_field = [&](const char* id, const std::string& value) { values[index_of(id)] = value; };
    set_field("game", "C:\\Games\\Star \"Topia\"\\");
    set_field("language", "German");
    set_field("profiles", "my profiles.txt");
    set_field("window", "borderless");
    set_field("resolution", "1920x1080");
    set_field("ui_scale", "2");
    set_field("integer_scale", "0");
    set_field("borders", "black");
    set_field("renderer", "gdi");
    set_field("station", "3");
    set_field("outside", "1");
    set_field("pause", "1");
    set_field("texture", "data/a b.ddt");
    set_field("shot", "a picture.bmp");
    set_field("quit", "1");
    set_field("background", "1");
    set_field("autopilot", "1");
    set_field("playintro", "3");
    set_field("credits", "20");
    set_field("showcase", "1");
    set_field("showcase_window", "10,20,800,600");
    set_field("showcase_speed", "max");
    set_field("showcase_sound", "1");
    set_field("showcase_hold", "1");
    const Options o = engine_reads(values);
    check(o.game == "C:\\Games\\Star \"Topia\"\\" && o.language == "German" && o.profiles == "my profiles.txt",
          "paths");
    check(o.skip_intro && o.renderer == "gdi" && o.station == 3 && o.outside && o.pause, "switches");
    check(o.texture == "data/a b.ddt" && o.shot == "a picture.bmp" && o.quit && o.background && o.autopilot &&
              o.play_intro == 3 && o.credits == 20,
          "developer switches");
    check(o.showcase && o.showcase_hold && o.showcase_sound && o.speed == 1 && o.tile[0] == 10 && o.tile[2] == 800 &&
              o.tile[3] == 600,
          "showcase switches, at 1x with sound");
    set_field("showcase_sound", "0");
    check(engine_reads(values).speed == 0, "as fast as it can");
    set_field("showcase_record", "a video.mp4");
    const Options filmed = engine_reads(values);
    check(filmed.record == "a video.mp4" && !filmed.showcase && filmed.autopilot, "a video has no window to watch");
    Settings s;
    for (const auto& entry : o.settings) set(s, entry.first, entry.second);
    check(s.window == WindowMode::kBorderless && s.width == 1920 && s.height == 1080 && s.ui_scale == 2 &&
              !s.integer_scale && !s.blur_borders,
          "display settings");

    const Options plain = engine_reads(launcher::load(""));
    check(plain.game.empty() && plain.station == 0 && !plain.quit && plain.shot.empty() && plain.skip_intro &&
              plain.play_intro < 0,
          "defaults");
}

RE_TEST(launcher_keeps_the_ini) {
    const std::string ini = temp_file("launcher_model.ini");
    std::ofstream(ini) << "# mine\nmusic=3\nwidth=800\nheight=600\nborders=nonsense\nlanguage=French\nshot=x.bmp\n";
    std::vector<std::string> values = launcher::load(ini);
    check(values[index_of("resolution")] == "800x600" && values[index_of("borders")] == "blur", "engine keys");
    check(values[index_of("language")] == "French" && values[index_of("shot")].empty(), "own keys, no one-time ones");
    values[index_of("resolution")] = "";
    values[index_of("station")] = "1";
    check(launcher::save(ini, values), "saved");
    const std::string text = read_text(ini);
    check(text.find("# mine\nmusic=3\n") == 0 && text.find("shot=x.bmp") != std::string::npos, "other lines kept");
    check(text.find("station=") == std::string::npos, "one-time fields not saved");
    const Settings s = load_settings(ini);
    check(s.width == 0 && s.height == 0, "automatic size");
}

// The window itself: every field is a control with the id 100 + its index.
RE_TEST(launcher_window_has_every_field) {
    const std::string ini = temp_file("launcher_window.ini");
    std::string command = std::string("\"") + STARTOPIA_LAUNCHER + "\" -background -ini \"" + ini + "\"";
    STARTUPINFOA startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    check(CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process) != 0,
          "launcher started");
    Search search = {process.dwProcessId, nullptr};
    // Shown is the last thing before the message loop, so a visible window is complete.
    for (int tries = 0; tries < 3000 && !search.window; ++tries, Sleep(100))
        EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                auto& s = *reinterpret_cast<Search*>(param);
                DWORD process_id = 0;
                GetWindowThreadProcessId(window, &process_id);
                char name[64] = {};
                GetClassNameA(window, name, sizeof(name));
                if (process_id == s.process && std::string(name) == "re-startopia-launcher" && IsWindowVisible(window))
                    s.window = window;
                return !s.window;
            },
            reinterpret_cast<LPARAM>(&search));
    check(search.window != nullptr, "launcher window");
    if (search.window) {
        check(MonitorFromWindow(search.window, MONITOR_DEFAULTTONULL) == nullptr, "on no monitor");
        for (size_t i = 0; i < launcher::fields().size(); ++i)
            check(GetDlgItem(search.window, 100 + static_cast<int>(i)) != nullptr,
                  std::string("control of ") + launcher::fields()[i].id);
        PostMessageA(search.window, WM_CLOSE, 0, 0);
    }
    if (WaitForSingleObject(process.hProcess, 60 * 1000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

// -set goes into the controls, -save reads them back into the file.
RE_TEST(launcher_saves_what_its_controls_say) {
    const std::string ini = temp_file("launcher_save.ini");
    std::ofstream(ini) << "width=1234\nheight=555\n";
    check(run_launcher("-ini \"" + ini +
                       "\" -set window=fullscreen -set ui_scale=3 -set integer_scale=0 -set borders=black "
                       "-set renderer=gdi -set mouse_capture=0 -set skip_intro=0 -set \"profiles=p q.txt\" "
                       "-set borders=nonsense -save -quit") == 0,
          "launcher -save");
    const Settings s = load_settings(ini);
    check(s.window == WindowMode::kFullscreen && s.width == 1234 && s.height == 555 && s.ui_scale == 3 &&
              !s.integer_scale && !s.blur_borders && !s.mouse_capture,
          "display settings written, a size that is no display mode kept");
    const std::string text = read_text(ini);
    check(text.find("renderer=gdi\n") != std::string::npos && text.find("skip_intro=0\n") != std::string::npos &&
              text.find("profiles=p q.txt\n") != std::string::npos &&
              text.find("language=English\n") != std::string::npos,
          "own keys written");
}

// A GOG or Steam copy, registered in the user's registry below a key of this run (-shops), fills the empty field.
RE_TEST(launcher_finds_a_shop_copy) {
    const std::string run = std::to_string(GetCurrentProcessId()), key = "Software\\re-startopia-test\\shops-" + run;
    const std::string gog = key + "\\GOG.com\\Games\\1207659100",
                      steam = key + "\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 243040";
    const auto set_value = [](const std::string& path, const char* name, const std::string& value) {
        HKEY handle = nullptr;
        check(RegCreateKeyExA(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &handle, nullptr) ==
                  ERROR_SUCCESS,
              "test key");
        RegSetValueExA(handle, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>(value.size()) + 1);
        RegCloseKey(handle);
    };
    char temp[MAX_PATH] = {};
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string root = std::string(temp) + "re-startopia-shop-test";
    CreateDirectoryA(root.c_str(), nullptr);
    const std::string game = stand_in_game(root), ini = temp_file("launcher_shop_" + run + ".ini");
    // Beside the launcher and in its working folder lies no game, as on a player's PC.
    const std::string args = "-ini \"" + ini + "\" -shops \"" + key + "\" -save -quit";

    check(launcher::shop_game(key).empty(), "no shop, no folder");
    check(run_launcher(args, root.c_str()) == 0 && read_text(ini).find("game=\n") != std::string::npos,
          "without a shop copy the field stays empty");

    set_value(steam, "InstallLocation", game + "\\");
    check(launcher::shop_game(key) == game, "Steam");
    set_value(gog, "path", root);
    check(launcher::shop_game(key) == game, "a registered folder without the game is passed over");
    set_value(gog, "path", game);
    set_value(steam, "InstallLocation", root);
    check(launcher::shop_game(key) == game, "GOG");

    DeleteFileA(ini.c_str());
    check(run_launcher(args, root.c_str()) == 0 && read_text(ini).find("game=" + game + "\n") != std::string::npos,
          "the launcher takes the shop copy");
    std::ofstream(ini) << "game=C:\\mine\n";
    check(run_launcher(args, root.c_str()) == 0 && read_text(ini).find("game=C:\\mine\n") != std::string::npos,
          "the player's folder stays");

    DeleteFileA(ini.c_str());
    for (std::string path : {gog, steam})  // the leaf and every key above it that is empty now
        while (path.size() > key.size() - 1 && RegDeleteKeyA(HKEY_CURRENT_USER, path.c_str()) == ERROR_SUCCESS)
            path.erase(path.find_last_of('\\'));
}

// -play: the launcher starts the game with the chosen settings, which draws one frame and ends.
// STARTOPIA_SHOTS=<folder> keeps pictures of the launcher's tabs.
RE_TEST_DATA(launcher_starts_the_game) {
    const std::string dir = game_dir + "/app", shot = temp_file("launcher_play.bmp"),
                      ini = temp_file("launcher_play.ini");
    check(run_launcher("-ini \"" + ini + "\" -set \"game=" + dir +
                       "\" -set language=German -set renderer=gdi -set resolution=800x600 -set \"shot=" + shot +
                       "\" -background -play") == 0,
          "launcher -play");
    check(read_text(shot).compare(0, 2, "BM") == 0, "the game drew a picture");
    check(read_text(ini).find("language=German\n") != std::string::npos, "the choice is kept");
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        for (int tab = 0; tab < 4; ++tab)
            check(run_launcher("-set \"game=" + dir + "\" -tab " + std::to_string(tab) + " -shot \"" + folder +
                               "/launcher-" + std::to_string(tab) + ".bmp\" -quit") == 0,
                  "picture of the launcher");
}
