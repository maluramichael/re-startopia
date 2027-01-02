// The launcher: every switch and every ini key has a control, its command line is what the engine reads, startopia.ini
// stays the player's file, and the game starts with what was chosen. Windows are invisible (background), the player's
// ini is never touched.
#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include <re/test.h>

#include "game_check.h"
#include "options.h"
#include "platform.h"
#include "platform/settings.h"
#include "re/launcher/command.h"
#include "re/launcher/system.h"
#include "shots.h"
#include "stand_in_game.h"
#include "startopia.h"

using namespace startopia;
using re::test::check;
namespace ui = re::launcher::ui;

namespace {

std::string temp_file(const std::string& name) {
    const std::string path = temp_folder() + process_id() + "_" + name;
    std::remove(path.c_str());
    return path;
}

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The launcher without a window: a folder of its own, a stand-in game and a named ini.
struct Rig {
    ui::BoxView view{launcher::theme()};
    launcher::Launcher launcher{launcher::info(), view};
    std::string dir, game, ini;

    // args empty: -data names the stand-in game.
    explicit Rig(const std::string& stored = std::string(), std::vector<std::string> args = {}) {
        static int count = 0;
        dir = temp_file("rig" + std::to_string(++count));
        make_folder(dir);
        game = stand_in_game(dir);
        ini = re::launcher::join_path(dir, "startopia.ini");
        std::remove(ini.c_str());
        if (!stored.empty()) std::ofstream(ini, std::ios::binary) << stored;
        if (args.empty()) args = {"-data", game};
        args.insert(args.begin(), {"-background", "-ini", ini});
        view.attach(launcher);
        launcher.start(dir, args);
    }
    std::string value(const char* id) const { return launcher.model.value(id); }
    void set(const char* id, const std::string& value) { check(launcher.set(id, value), std::string("set ") + id); }

    // The command line as the engine reads it.
    Options engine_reads() {
        const std::vector<std::string> args = re::launcher::split_command_line(launcher.command_preview());
        std::vector<const char*> argv;
        argv.reserve(args.size());
        for (const std::string& a : args) argv.push_back(a.c_str());  // the first is the program
        // The tests run in background mode, which the parser would take over: here only the switches count.
        const std::string mode = re::launcher::env_value("STARTOPIA_BACKGROUND");
        re::launcher::set_env("STARTOPIA_BACKGROUND", "0");
        Options out = parse(static_cast<int>(argv.size()), argv.data());
        re::launcher::set_env("STARTOPIA_BACKGROUND", mode);
        return out;
    }
};

// A value of a key=value file as the engine reads it, empty if it is not there.
std::string stored(const std::string& ini, const std::string& key) {
    std::string value;
    for (const auto& line : load_lines(ini))
        if (line.first == key) value = line.second;
    return value;
}

// Runs the launcher and says its exit code, -1 if it did not start or hung; the limit is as generous as for the engine
// (gfx_test.cpp).
int run_launcher(const std::vector<std::string>& args) {
    re::launcher::Run start;
    start.exe = STARTOPIA_LAUNCHER;
    start.args = args;
    start.wait = true;
    start.inherit_output = true;
    start.timeout_ms = 6 * 60 * 1000;
    const re::launcher::RunResult result = re::launcher::run(start);
    std::printf("launcher: exit code %d %s\n", result.exit_code, result.error.c_str());
    return result.started && !result.timed_out ? result.exit_code : -1;
}

}  // namespace

RE_TEST(launcher_has_a_control_for_every_switch_and_setting) {
    const std::string parser = read_text(std::string(STARTOPIA_SOURCE) + "/app/options.cpp");
    const std::regex comparison("a == \"(-[a-z][a-z-]*)\"");
    std::set<std::string> switches;
    for (std::sregex_iterator it(parser.begin(), parser.end(), comparison), end; it != end; ++it)
        switches.insert((*it)[1]);
    check(switches.size() >= 15, "the parser's switches found");
    switches.erase("-game");  // the second spelling of -data

    Rig rig;
    for (const std::string& s : rig.launcher.model.uncovered_switches({switches.begin(), switches.end()}))
        check(false, "the launcher offers " + s);
    std::set<std::string> one_time, keys;
    for (const re::launcher::Control& control : rig.launcher.model.controls()) {
        check(!control.has_arg || control.arg.name.empty() || switches.count(control.arg.name),
              "the engine knows " + control.arg.name);
        if (control.has_arg && control.ini.empty()) one_time.insert(control.id);
        for (const re::launcher::IniRef& ref : control.ini) keys.insert(ref.key);
    }
    for (const auto& entry : entries(Settings()))
        check(keys.count(entry.first) == 1, "the launcher has the setting " + entry.first);
    check(one_time == std::set<std::string>{"station", "outside", "pause", "texture", "shot", "quit", "background",
                                            "playintro", "credits", "autopilot", "showcase", "showcase_window",
                                            "showcase_speed", "showcase_sound", "showcase_hold", "showcase_record",
                                            "showcase_nomusic"},
          "only these count for one start");
    check(ui::theme_problems(launcher::theme()).empty(), "the colours can be read");
}

RE_TEST(launcher_command_line_is_read_by_the_engine) {
    Rig rig;
    const Options plain = rig.engine_reads();
    check(plain.game == rig.game && plain.station == 0 && !plain.quit && plain.shot.empty() && !plain.background &&
              plain.skip_intro && plain.play_intro < 0 && plain.speed == 1 && plain.profiles.empty(),
          "defaults");

    rig.set("language", "German");
    rig.set("profiles", "my profiles.txt");
    rig.set("window", "borderless");
    rig.set("resolution", "1920x1080");
    rig.set("ui_scale", "2");
    rig.set("integer_scale", "0");
    rig.set("borders", "black");
    rig.set("renderer", "gdi");
    rig.set("station", "3");
    rig.set("outside", "1");
    rig.set("pause", "1");
    rig.set("texture", "data/a b.ddt");
    rig.set("shot", "a picture.bmp");
    rig.set("quit", "1");
    rig.set("background", "1");
    rig.set("autopilot", "1");
    rig.set("playintro", "3");
    rig.set("credits", "20");
    rig.set("showcase", "1");
    rig.set("showcase_window", "10,20,800,600");
    rig.set("showcase_speed", "max");
    rig.set("showcase_sound", "1");
    rig.set("showcase_hold", "1");
    rig.set("showcase_nomusic", "1");
    const Options o = rig.engine_reads();
    check(o.language == "German" && o.profiles == "my profiles.txt", "paths");
    check(o.skip_intro && o.renderer == "gdi" && o.station == 3 && o.outside && o.pause, "switches");
    check(o.texture == "data/a b.ddt" && o.shot == "a picture.bmp" && o.quit && o.background && o.autopilot &&
              o.play_intro == 3 && o.credits == 20,
          "developer switches");
    check(o.showcase && o.showcase_hold && o.showcase_nomusic && o.showcase_sound && o.speed == 1 && o.tile[0] == 10 &&
              o.tile[2] == 800 && o.tile[3] == 600,
          "showcase switches, at 1x with sound");
    rig.set("showcase_sound", "0");
    check(rig.engine_reads().speed == 0, "as fast as it can");
    rig.set("showcase_record", "a video.mp4");
    const Options filmed = rig.engine_reads();
    check(filmed.record == "a video.mp4" && !filmed.showcase && filmed.autopilot, "a video has no window to watch");
    Settings s;
    for (const auto& entry : o.settings) set(s, entry.first, entry.second);
    check(s.window == WindowMode::kBorderless && s.width == 1920 && s.height == 1080 && s.ui_scale == 2 &&
              !s.integer_scale && !s.blur_borders,
          "display settings");
}

// What would leave a game behind that nothing ends, or do nothing, stays off the command line.
RE_TEST(launcher_passes_only_what_can_work) {
    Rig rig;
    rig.set("background", "1");
    rig.set("outside", "1");
    rig.set("pause", "1");
    const Options o = rig.engine_reads();
    check(!o.background && !o.outside && !o.pause, "no hidden game, no mission switches without a mission");
    rig.set("autopilot", "1");
    check(rig.engine_reads().background, "the autopilot ends the run");
}

RE_TEST(launcher_keeps_the_ini) {
    const std::string before =
        "# mine\r\nmusic=3\r\nwidth=800\r\nheight=600\r\nborders=nonsense\r\nwindow=window\r\nlanguage=French\r\n"
        "shot=x.bmp\r\nui_scale=4\r\n";
    Rig rig(before);
    check(rig.value("resolution") == "800x600" && rig.value("ui_scale") == "4", "engine keys");
    check(rig.value("borders") == "blur" && rig.value("window") == "windowed", "read as the engine reads them");
    check(rig.value("language") == "French" && rig.value("shot").empty(), "own keys, no one-time ones");
    check(rig.launcher.save() && read_text(rig.ini) == before, "nothing changed, nothing written");

    rig.set("resolution", "0x0");
    rig.set("station", "1");
    rig.set("mouse_capture", "0");
    check(rig.launcher.save(), "saved");
    const std::string text = read_text(rig.ini);
    check(text.find("# mine\r\nmusic=3\r\n") == 0 && text.find("borders=nonsense\r\n") != std::string::npos &&
              text.find("shot=x.bmp\r\n") != std::string::npos,
          "other lines kept: " + text);
    check(text.find("station=") == std::string::npos, "one-time fields not saved");
    const Settings s = load_settings(rig.ini);
    check(s.width == 0 && s.height == 0 && !s.mouse_capture, "automatic size: " + text);

    Rig odd("width=1234\r\nheight=555\r\n");
    check(odd.value("resolution") == "1234x555", "a size that is no display mode is kept");
    Rig half("width=800\r\nheight=0\r\n");
    check(half.value("resolution") == "0x0", "half a size is the automatic one");
    for (const std::string card : {"d3d9", "gl"}) {
        Rig renderer("renderer=" + card + "\r\n");
        check(renderer.value("renderer") == (card == kCardRenderer ? card : "auto"), card + " only where it is built");
    }
}

RE_TEST(launcher_refuses_what_the_engine_would_not_take) {
    const std::string before = "music=3\r\n";
    Rig rig(before);
    const std::pair<const char*, const char*> wrong[] = {{"resolution", "800 x 600"}, {"station", "two"},
                                                         {"playintro", "a"},          {"credits", "1.5"},
                                                         {"borders", "purple"},       {"showcase_window", "1,2,0,0"}};
    for (const auto& [id, value] : wrong) {
        rig.launcher.reset_defaults();
        rig.launcher.set(id, value);
        check(!rig.launcher.problems(false).empty(), std::string(id) + " = " + value);
    }
    rig.launcher.reset_defaults();
    rig.launcher.set("borders", "purple");
    check(!rig.launcher.save() && read_text(rig.ini) == before, "Save writes nothing while a value is wrong");

    const std::string missing = re::launcher::join_path(rig.game, "data/Avatar/avatar.SSM");
    std::remove(missing.c_str());
    rig.launcher.recheck();
    check(!rig.launcher.folder_state().ok &&
              rig.launcher.folder_state().text.find("data/Avatar/avatar.SSM") != std::string::npos,
          "an incomplete game is named: " + rig.launcher.folder_state().text);
}

RE_TEST(launcher_lists_the_languages_of_the_copy) {
    Rig rig;
    for (const char* folder : {"text", "text/English", "text/German"})
        make_folder(re::launcher::join_path(rig.game, folder));
    rig.launcher.reload();
    const re::launcher::Control* language = rig.launcher.model.find("language");
    check(language->choices.size() == 2 && language->choices[1].value == "German", "the folders of text");
}

// Every page draws, at the usual size and in the smallest window.
RE_TEST(launcher_box_shows_every_page) {
    Rig rig;
    std::vector<std::string> pages;
    for (const re::launcher::Page& page : rig.launcher.model.visible_pages()) pages.push_back(page.id);
    check(pages == std::vector<std::string>{"game", "picture", "sound", "controls", "autopilot", "workshop"},
          "the pages");
    for (const std::pair<int, int> size : {std::pair<int, int>{960, 640}, {640, 480}}) {
        rig.view.resize(size.first, size.second, 1);
        for (const std::string& page : pages) {
            rig.view.show(page, std::string());
            check(rig.view.render().width() == size.first, "drawn: " + page);
        }
    }
}

// -set goes into the controls, -save writes them into the file.
RE_TEST(launcher_saves_what_its_controls_say) {
    const std::string ini = temp_file("launcher_save.ini");
    std::ofstream(ini) << "width=1234\nheight=555\n";
    check(run_launcher({"-ini",  ini,
                        "-set",  "window=fullscreen",
                        "-set",  "ui_scale=3",
                        "-set",  "integer_scale=0",
                        "-set",  "borders=black",
                        "-set",  "renderer=gdi",
                        "-set",  "mouse_capture=0",
                        "-set",  "skip_intro=0",
                        "-set",  "profiles=p q.txt",
                        "-set",  "music_volume=35",
                        "-save", "-quit"}) == 0,
          "launcher -save");
    const Settings s = load_settings(ini);
    check(s.window == WindowMode::kFullscreen && s.width == 1234 && s.height == 555 && s.ui_scale == 3 &&
              !s.integer_scale && !s.blur_borders && !s.mouse_capture,
          "display settings written, a size that is no display mode kept");
    check(stored(ini, "renderer") == "gdi" && stored(ini, "skip_intro") == "0" && stored(ini, "profiles") == "p q.txt",
          "own keys written");
    check(s.music_volume == 35 && s.sfx_volume == 100, "the volume that was set, the others as before");
    check(run_launcher({"-ini", ini, "-set", "nonsense=1", "-quit"}) == 2, "an unknown setting");
}

#ifdef _WIN32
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
    const std::string root = temp_file("shop");
    CreateDirectoryA(root.c_str(), nullptr);
    const std::string game = stand_in_game(root);
    const auto found = [&](const std::string& stored) { return Rig(stored, {"-shops", key}).value("game_dir"); };

    check(shop_game(key).empty() && found("").empty(), "no shop, no folder");
    set_value(steam, "InstallLocation", game + "\\");
    check(shop_game(key) == game, "Steam");
    set_value(gog, "path", root);
    check(shop_game(key) == game, "a registered folder without the game is passed over");
    set_value(gog, "path", game);
    set_value(steam, "InstallLocation", root);
    check(shop_game(key) == game, "GOG");
    check(found("") == game, "the launcher takes the shop copy");
    Rig mine;
    check(found("game=" + mine.game + "\r\n") == mine.game, "the player's folder stays");

    for (std::string path : {gog, steam})  // the leaf and every key above it that is empty now
        while (path.size() > key.size() - 1 && RegDeleteKeyA(HKEY_CURRENT_USER, path.c_str()) == ERROR_SUCCESS)
            path.erase(path.find_last_of('\\'));
}
#endif

// -play: the launcher starts the game with the chosen settings, which draws one frame and ends.
// STARTOPIA_SHOTS=<folder> keeps pictures of the launcher's views.
RE_TEST_DATA(launcher_starts_the_game) {
    const std::string dir = game_dir + "/app", shot = temp_file("launcher_play.bmp"),
                      ini = temp_file("launcher_play.ini");
    check(run_launcher({"-ini", ini, "-data", dir, "-set", "language=German", "-set", "renderer=gdi", "-set",
                        "resolution=800x600", "-set", "shot=" + shot, "-background", "-play"}) == 0,
          "launcher -play");
    check(read_text(shot).compare(0, 2, "BM") == 0, "the game drew a picture");
    check(stored(ini, "language") == "German", "the choice is kept");
    if (const char* folder = shots_folder())
        for (const std::string tab : {"", "game", "picture", "sound", "controls", "autopilot", "workshop"}) {
            std::vector<std::string> args = {"-data", dir, "-size", "960x640"};
            if (!tab.empty()) args.insert(args.end(), {"-tab", tab});
            args.insert(
                args.end(),
                {"-shot", std::string(folder) + "/launcher-" + (tab.empty() ? "start" : tab) + ".png", "-quit"});
            check(run_launcher(args) == 0, "picture of the launcher");
        }
}
