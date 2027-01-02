// The menu behind F10: its rows and keys, every level its teleporter offers, and the game itself with posted key
// messages.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <re/test.h>

#include "menu/front_end.h"
#include "menu/internal_menu.h"
#include "menu/own_text.h"
#include "platform.h"
#include "platform/files.h"
#include "shots.h"
#include "startup.h"
#include "station_play.h"
#include "world/sandbox.h"

using namespace startopia;
using re::test::check;

RE_TEST(renderer_choices_match_platform) {
    std::vector<std::string> choices;
    for (const char* choice : renderer_choices()) choices.emplace_back(choice);
#ifdef _WIN32
    check(choices == std::vector<std::string>{"auto", "d3d9", "gdi"}, "Windows renderer choices in menu order");
#else
    check(choices == std::vector<std::string>{"auto", "gl", "gdi"}, "renderer choices outside Windows in menu order");
#endif
    // What an ini from another system asks for.
    for (const std::string& choice : choices) check(stored_renderer(choice) == choice, choice + " is kept");
    for (const std::string card : {"d3d9", "gl"})
        check(stored_renderer(card) == (card == kCardRenderer ? card : "auto"), card + " only where it is built");
}

namespace {

using Kind = Input::Kind;

Input down(int key, bool repeat = false) {
    return {Kind::kKey, 0, 0, 0, 0, key, repeat};
}
Input up(int key) {
    return {Kind::kKeyUp, 0, 0, 0, 0, key};
}
Input enter(bool repeat = false) {
    return {Kind::kChar, 0, 0, '\r', 0, keys::kReturn, repeat};
}
Input escape(bool repeat = false) {
    return {Kind::kEscape, 0, 0, 0, 0, keys::kEscape, repeat};
}

void tap(InternalMenu& menu, int key) {
    menu.input(down(key));
    menu.input(up(key));
}

InternalMenu::Choices choices(const std::string& dir) {
    FrontEnd front(dir, "English", "");
    return {front.levels(), installed_languages(dir), {{1024, 768}, {1920, 1080}}};
}

std::map<std::string, std::string> values() {
    return {{"window", "windowed"}, {"width", "0"},          {"height", "0"},     {"ui_scale", "0"},
            {"menu_key", "F10"},    {"language", "English"}, {"renderer", "auto"}};
}

// From a freshly opened menu to the row with the level.
void to_teleporter(InternalMenu& menu) {
    tap(menu, keys::kF10);
    tap(menu, keys::kPageUp);
}

}  // namespace

RE_TEST_DATA(internal_menu_teleports) {
    const std::string dir = game_dir + "/app";
    const InternalMenu::Choices offered = choices(dir);
    std::vector<int> folders;
    folders.reserve(offered.levels.size());
    for (const Mission& level : offered.levels) folders.push_back(level.folder);
    const std::vector<int> campaign = {1, 2, 3, 11, 12, 5, 6, 7, 8, 9};
    check(folders.size() > campaign.size() && std::equal(campaign.begin(), campaign.end(), folders.begin()),
          "the campaign comes first, in its order");
    for (const int folder : {30, 34, kSandboxMission})
        check(std::count(folders.begin(), folders.end(), folder) == 1, "offers folder " + std::to_string(folder));
    for (const int folder : {0, 90})
        check(!std::count(folders.begin(), folders.end(), folder), "a folder without a script is not offered");

    InternalMenu menu(dir, offered, values);
    menu.set_view(1280, 960, 2);
    check(!menu.input(down(keys::kUp)) && !menu.input(enter()) && !menu.input(escape()), "closed, it takes nothing");
    check(menu.input(down(keys::kF10)) && menu.is_open(), "F10 opens it");
    tap(menu, keys::kPageUp);  // Picture to Game
    tap(menu, keys::kDown);    // Language to Skip intro films
    check(menu.selected() == "Game/Skip intro films=On", "missing skip_intro defaults to on");
    tap(menu, keys::kPageDown);  // Game to Teleporter
    check(menu.input(down(keys::kF10, true)) && menu.is_open(), "held down it stays open");
    check(menu.input(up(keys::kF10)), "and the release is its own");

    tap(menu, keys::kPageUp);
    check(menu.selected().rfind("Game/", 0) == 0, "without cheats there is no teleporter: " + menu.selected());
    menu.set_developer(true);
    tap(menu, keys::kPageDown);
    check(menu.selected().rfind("Teleporter/Level=Mission 1", 0) == 0, menu.selected());
    tap(menu, keys::kRight);
    check(menu.selected().rfind("Teleporter/Level=Mission 2", 0) == 0, menu.selected());
    tap(menu, keys::kDown);
    tap(menu, keys::kDown);
    menu.input(down(keys::kReturn));
    menu.input(enter());
    const auto jump = menu.take_jump();
    check(jump && jump->folder == 2 && !jump->everything && !menu.is_open(), "Go there jumps to mission 2");
    check(menu.input(enter(true)), "Enter held down does nothing in the game");
    check(menu.input(up(keys::kReturn)), "nor its release");
    check(!menu.input(enter()), "the next Enter is the game's again");

    tap(menu, keys::kF10);
    check(menu.input(escape()) && !menu.is_open(), "Esc closes it");
    check(menu.input(escape(true)), "Esc held down does not open the game's menu");
    menu.input(up(keys::kEscape));
    check(!menu.input(escape()), "Esc is the game's again");

    // What the player changes comes out as words of startopia.ini.
    tap(menu, keys::kF10);
    tap(menu, keys::kPageDown);  // from Teleporter round to Picture
    tap(menu, keys::kRight);     // window
    tap(menu, keys::kDown);
    tap(menu, keys::kRight);  // resolution
    const std::vector<std::pair<std::string, std::string>> expected = {
        {"window", "borderless"}, {"width", "1024"}, {"height", "768"}};
    check(menu.take_changes() == expected, "window and size");

    // The performance display is two rows below the renderer.
    tap(menu, keys::kDown);
    for (int i = 0; i < 3; ++i) tap(menu, keys::kDown);
    tap(menu, keys::kDown);
    check(menu.selected() == "Picture/Performance display=Off", menu.selected());
    tap(menu, keys::kRight);
    tap(menu, keys::kDown);
    check(menu.selected() == "Picture/Corner of the display=Top right", menu.selected());
    tap(menu, keys::kRight);
    check(
        menu.take_changes() == std::vector<std::pair<std::string, std::string>>{{"performance_display", "small"},
                                                                                {"performance_corner", "bottom_left"}},
        "the words of the performance display");

    // Another key for the menu counts at once, and the menu stays.
    tap(menu, keys::kPageDown);  // Sound
    for (const char* row : {"Sound/Master=100", "Sound/Music=100", "Sound/Effects=100", "Sound/Voices=100"}) {
        check(menu.selected() == row, menu.selected());
        tap(menu, keys::kDown);
    }
    tap(menu, keys::kDown);
    tap(menu, keys::kLeft);
    check(menu.take_changes() == std::vector<std::pair<std::string, std::string>>{{"music_volume", "95"}},
          "a step of five, as startopia.ini says it");
    tap(menu, keys::kPageDown);  // Controls
    tap(menu, keys::kDown);
    tap(menu, keys::kRight);
    check(menu.selected() == "Controls/Key of this menu=F11", menu.selected());

    // With the mouse: the tab, then down the rows until Go there answers.
    InternalMenu pointed(dir, offered, values);
    pointed.set_view(1280, 960, 2);
    pointed.set_developer(true);
    to_teleporter(pointed);
    std::optional<InternalMenu::Jump> clicked;
    for (int y = 0; y < 960 && !clicked && pointed.is_open(); y += 6) {
        pointed.input({Kind::kPress, 640, y});
        pointed.input({Kind::kRelease, 640, y});
        clicked = pointed.take_jump();
    }
    check(clicked.has_value(), "Go there answers a click");

    // The pictures for whoever looks: STARTOPIA_SHOTS=<folder>.
    if (!shots_folder()) return;
    FrontEnd front(dir, "English", "");
    StationPlay play(dir, 2, false, "English", 1u);
    const auto shot = [&](Frame frame, const std::string& name) {
        InternalMenu shown(dir, offered, values);
        shown.set_view(1280, 960, 2);
        shown.set_developer(true);
        shown.input({Kind::kMove, 1100, 700});
        if (name == "f10-teleporter-main-menu" || name == "f10-teleporter-mission")
            to_teleporter(shown);
        else
            tap(shown, keys::kF10);
        if (name == "f10-sound") tap(shown, keys::kPageDown);
        shown.draw(frame);
        Image image(1280, 960);
        compose(frame, image);
        keep_shot(name, image, "write " + name);
    };
    const Layout menus = make_layout(1280, 960, 0, true, true);
    front.move(menus.scene_x(1100), menus.scene_y(700));
    shot(front.frame(menus), "f10-settings");
    shot(front.frame(menus), "f10-sound");
    shot(front.frame(menus), "f10-teleporter-main-menu");
    play.set_layout(make_layout(1280, 960, 0, true, false));
    play.point(1100, 700);
    shot(play.view(0, true), "f10-teleporter-mission");
}

// What the teleporter offers must load and run.
RE_TEST_DATA(internal_menu_every_level_loads) {
    const std::string dir = game_dir + "/app";
    FrontEnd front(dir, "English", "");
    for (const Mission& level : front.levels()) {
        const std::string name = "folder " + std::to_string(level.folder) + " (" + level.title + ")";
        try {
            StationPlay play(dir, level.folder, false, "English", 1u);
            for (int round = 0; round < 60; ++round) play.world.step(), play.script.step(play.world);
            play.set_layout(Layout());
            check(!play.view(10, true).triangles.empty(), name + " draws nothing");
        } catch (const std::exception& e) {
            check(false, name + ": " + e.what());
        }
    }
    StationPlay rich(dir, 1, false, "English", 1u);
    rich.give_everything();
    for (int round = 0; round < 12; ++round) rich.world.step(), rich.script.step(rich.world);
    check(rich.world.can_order("laboratory") && rich.world.can_order("dry_dock"), "every room is known");
    check(rich.world.energy.stored >= 90000, "the energy is " + std::to_string(rich.world.energy.stored));
}

#ifdef _WIN32
namespace {

int window_menus = 0;  // times Windows was asked for the window's own menu

LRESULT CALLBACK count_window_menus(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const auto* sent = reinterpret_cast<const CWPSTRUCT*>(lp);
        if (sent->message == WM_SYSCOMMAND && (sent->wParam & 0xFFF0) == SC_KEYMENU) ++window_menus;
        if (sent->message == WM_ENTERMENULOOP) EndMenu();  // else the test would stand in it
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

}  // namespace

// F10 reaches the game and not the window's own menu, which would take the arrows.
RE_TEST(internal_menu_key_is_kept_by_the_window) {
    Window window("test", 640, 480, true);
    const HHOOK hook = SetWindowsHookExA(WH_CALLWNDPROC, count_window_menus, nullptr, GetCurrentThreadId());
    check(hook != nullptr, "the hook");
    window_menus = 0;
    std::vector<Input> got;
    PostMessageA(window.hwnd(), WM_SYSKEYDOWN, VK_F10, 1);
    PostMessageA(window.hwnd(), WM_SYSKEYUP, VK_F10, static_cast<LPARAM>(0xC0000001u));
    window.pump([&](const Input& input) { got.push_back(input); });
    UnhookWindowsHookEx(hook);
    check(window_menus == 0, "F10 opens no menu of the window");
    check(got.size() == 2 && got[0].kind == Kind::kKey && got[0].key == keys::kF10 && got[1].kind == Kind::kKeyUp &&
              got[1].key == keys::kF10,
          "the game gets it, down and up");
}

namespace {

// The game, hidden, with what it prints going to a file. Ends it, by its own handle, if it does not end itself.
struct Game {
    PROCESS_INFORMATION process = {};
    std::string output;
    HWND window = nullptr;
    size_t read = 0;  // of the output, up to here the lines have been waited for

    explicit Game(const std::string& arguments) {
        output = temp_folder() + "startopia-menu-" + std::to_string(GetCurrentProcessId()) + ".txt";
        std::string command = std::string("\"") + STARTOPIA_APP + "\" " + arguments;
        SECURITY_ATTRIBUTES inherited = {sizeof(inherited), nullptr, TRUE};
        const HANDLE file = CreateFileA(output.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherited, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        check(file != INVALID_HANDLE_VALUE, "a file for the output");
        STARTUPINFOA startup = {sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = startup.hStdError = file;
        SetEnvironmentVariableA("STARTOPIA_MENU_TEST", "cheats");
        const BOOL started =
            CreateProcessA(nullptr, &command[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process);
        SetEnvironmentVariableA("STARTOPIA_MENU_TEST", nullptr);
        CloseHandle(file);
        check(started != 0, "the game starts");
    }
    ~Game() {
        if (!process.hProcess) return;
        if (WaitForSingleObject(process.hProcess, 0) != WAIT_OBJECT_0) {
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, 5000);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // The rest of the next line that begins with `start`. A failed check if it does not come within two minutes.
    std::string wait(const std::string& start) {
        for (int tries = 0; tries < 2400; ++tries) {
            std::ifstream in(output, std::ios::binary);
            in.seekg(static_cast<std::streamoff>(read));
            for (std::string line; std::getline(in, line);) {
                if (in.eof()) break;  // not written to its end yet
                const size_t next = static_cast<size_t>(in.tellg());
                if (!line.empty() && line.back() == '\r') line.pop_back();
                read = next;
                if (line.rfind(start, 0) == 0) return line.substr(start.size());
            }
            if (WaitForSingleObject(process.hProcess, 50) == WAIT_OBJECT_0) break;
        }
        check(false, "the game did not say \"" + start + "\"");
        return "";
    }

    void find_window() {
        struct Search {
            DWORD pid;
            HWND found;
        } search = {process.dwProcessId, nullptr};
        EnumWindows(
            [](HWND window_, LPARAM param) -> BOOL {
                auto* wanted = reinterpret_cast<Search*>(param);
                DWORD pid = 0;
                char name[64] = {};
                GetWindowThreadProcessId(window_, &pid);
                GetClassNameA(window_, name, sizeof(name));
                if (pid != wanted->pid || std::string(name) != "StartopiaEngineWindow") return TRUE;
                wanted->found = window_;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&search));
        window = search.found;
        check(window != nullptr, "the game's window");
    }

    // A key as the keyboard sends it: F10 as a system key, the others plain.
    void key(int code, bool pressed) {
        const bool system = code == VK_F10, extended = code >= VK_PRIOR && code <= VK_DOWN;
        LPARAM bits = 1 | static_cast<LPARAM>(MapVirtualKeyA(code, 0) << 16) | (extended ? 1 << 24 : 0);
        if (!pressed) bits |= static_cast<LPARAM>(0xC0000000u);
        const UINT message = system ? (pressed ? WM_SYSKEYDOWN : WM_SYSKEYUP) : (pressed ? WM_KEYDOWN : WM_KEYUP);
        check(PostMessageA(window, message, static_cast<WPARAM>(code), bits) != 0, "the key is posted");
    }
    void press(int code) {
        key(code, true);
        key(code, false);
    }

    // Ctrl is asked for from the keyboard's state, which posted messages do not change: set in the game's thread.
    void press_ctrl(int code) {
        const DWORD game = GetWindowThreadProcessId(window, nullptr), own = GetCurrentThreadId();
        check(AttachThreadInput(own, game, TRUE) != 0, "the game's keyboard");
        BYTE state[256] = {};
        GetKeyboardState(state);
        state[VK_CONTROL] |= 0x80;
        SetKeyboardState(state);
        press(code);
        wait("performance display: ");
        state[VK_CONTROL] &= 0x7F;
        SetKeyboardState(state);
        AttachThreadInput(own, game, FALSE);
    }

    // Whether the window shows a frame rate in one of its colours. STARTOPIA_SHOTS=<folder> keeps the picture.
    bool shows_frame_rate(const std::string& name) const {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const Image shown = window_picture(window);
        keep_shot(name, shown, "write " + name);
        size_t found = 0;
        for (int y = 0; y < shown.h / 4; ++y)
            for (int x = shown.w / 2; x < shown.w; ++x) {
                const uint32_t pixel = shown.at(x, y) & 0xFFFFFF;
                found += pixel == 0x60E060 || pixel == 0xFFD040 || pixel == 0xFF6060;
            }
        return found > 20;
    }
};

}  // namespace

// From the main menu and from a level, with real key messages.
RE_TEST_DATA(app_internal_menu_teleports) {
    Game game("-background -skipintro -game \"" + game_dir + "/app\" -profiles \"" + temp_folder() +
              "startopia-menu-profiles.txt\"");
    game.wait("menu: ready");
    game.find_window();

    // Ctrl+F11 goes through the levels of the performance display, in the menu.
    check(!game.shows_frame_rate("game-menu-off"), "off at the start");
    game.press_ctrl(VK_F11);
    check(game.shows_frame_rate("game-menu-small"), "small in the menu");
    game.press_ctrl(VK_F11);
    check(game.shows_frame_rate("game-menu-detailed"), "detailed in the menu");

    game.press(VK_F10);
    game.wait("menu: Picture/");
    game.press(VK_PRIOR);
    game.wait("menu: Teleporter/Level=Mission 1");
    game.press(VK_RIGHT);
    game.wait("menu: Teleporter/Level=Mission 2");
    game.press(VK_DOWN);
    game.press(VK_DOWN);
    game.wait("menu: Teleporter/Go there");
    game.press(VK_RETURN);
    game.wait("teleporter: mission 2 runs");

    // In the level: it stands still while the menu is open.
    std::this_thread::sleep_for(std::chrono::seconds(2));
    check(game.shows_frame_rate("game-mission-detailed"), "detailed in a mission");
    game.press_ctrl(VK_F11);
    check(!game.shows_frame_rate("game-mission-off"), "off in a mission");
    game.press_ctrl(VK_F11);
    check(game.shows_frame_rate("game-mission-small"), "small in a mission");
    game.press(VK_F10);
    const std::string opened = game.wait("menu: open, round ");
    std::this_thread::sleep_for(std::chrono::seconds(2));
    game.press(VK_F10);
    check(game.wait("menu: closed, round ") == opened && !opened.empty() && opened != "0",
          "the level ran until F10 and stood still until the next");

    game.press(VK_F10);
    game.wait("menu: Teleporter/Go there");
    game.press(VK_UP);
    game.press(VK_UP);
    game.wait("menu: Teleporter/Level=Mission 2");
    game.press(VK_RIGHT);
    game.wait("menu: Teleporter/Level=Mission 3");
    game.press(VK_DOWN);
    game.press(VK_DOWN);
    game.press(VK_RETURN);
    game.wait("teleporter: mission 3 runs");

    check(PostMessageA(game.window, WM_CLOSE, 0, 0) != 0, "close");
    check(WaitForSingleObject(game.process.hProcess, 60000) == WAIT_OBJECT_0, "the game ends");
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(game.process.hProcess, &code);
    check(code == 0, "exit code " + std::to_string(code));
}
#endif
