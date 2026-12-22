// startopia.exe: the game. Without a texture it starts into the menus, like the original.
//   startopia [-game <dir>] [-renderer d3d9|gdi|auto] [-language <name>] [-profiles <file>] [-skipintro]
//             [-mode window|borderless|fullscreen] [-res <w>x<h>] [-uiscale <n>] [-integer 0|1] [-borders blur|black]
//             [-background] [-quit] [-shot <file.bmp>] [-station <mission> [-outside] [-pause]]
//             [texture]
// -shot and -quit draw one frame and end; both imply background mode, which is silent. A texture path (relative to the
// game folder) shows that texture instead of the menus, -station the first segment of a mission, with -outside the
// whole station from outside, with -pause under the pause menu that Esc opens. In the station: cursor keys or the mouse
// at an edge move, Insert, Delete and the wheel change the height, the middle button or right Ctrl held looks around. A
// click beams a crate into the pattern buffer, puts it down or unpacks it; r turns the blueprint, the right button
// drops it. A plan of free size takes two corners; a click on an edge or corner resizes it, one inside moves it, and
// Accept goes on to bunks and a door, Accept again builds. A click on the finished room furnishes it anew.
// Window: startopia.ini beside the exe (platform/settings.h), the switches above go before it, unattended runs do not
// read it. Alt+Enter and Options of the main menu change it and write it.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <re/background.h>
#include <re/log.h>
#include <re/mem_limit.h>
#include <re/viewport.h>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tfa.h"
#include "formats/tga.h"
#include "gfx/bmp.h"
#include "gfx/layout.h"
#include "gfx/renderer.h"
#include "menu/front_end.h"
#include "platform/audio.h"
#include "platform/settings.h"
#include "platform/window.h"
#include "station_play.h"
#include "world/station.h"

namespace {

using namespace startopia;

struct Options {
    std::string game, renderer = "auto", shot, texture, language = "English", profiles;
    bool background = false, quit = false;
    int station = 0;  // mission number, 0: none
    bool outside = false, pause = false;
    std::vector<std::pair<std::string, std::string>> settings;  // switches that go before startopia.ini
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool has_value = i + 1 < argc;
        if (a == "-game" && has_value)
            o.game = argv[++i];
        else if (a == "-renderer" && has_value)
            o.renderer = argv[++i];
        else if (a == "-shot" && has_value)
            o.shot = argv[++i];
        else if (a == "-language" && has_value)
            o.language = argv[++i];
        else if (a == "-profiles" && has_value)
            o.profiles = argv[++i];
        else if (a == "-station" && has_value)
            o.station = std::atoi(argv[++i]);
        else if (a == "-outside")
            o.outside = true;
        else if (a == "-pause")
            o.pause = true;
        else if ((a == "-mode" || a == "-uiscale" || a == "-integer" || a == "-borders" || a == "-res") && has_value) {
            const std::string value = argv[++i], key = a == "-mode"      ? "window"
                                                       : a == "-uiscale" ? "ui_scale"
                                                       : a == "-integer" ? "integer_scale"
                                                                         : a.substr(1);
            Settings probe;
            int w = 0, h = 0;
            if (a == "-res" && parse_size(value, w, h)) {
                o.settings.emplace_back("width", std::to_string(w));
                o.settings.emplace_back("height", std::to_string(h));
            } else if (a != "-res" && set(probe, key, value)) {
                o.settings.emplace_back(key, value);
            } else {
                throw std::runtime_error("bad value for " + a + ": " + value);
            }
        } else if (a == "-skipintro")
            continue;  // there are no intro films yet; the switch of the original is accepted already
        else if (a == "-quit")
            o.quit = true;
        else if (a == "-background")
            o.background = true;
        else if (!a.empty() && a[0] != '-')
            o.texture = a;
        else
            throw std::runtime_error("unknown argument " + a);
    }
    if (o.renderer != "auto" && o.renderer != "d3d9" && o.renderer != "gdi")
        throw std::runtime_error("-renderer takes d3d9, gdi or auto");
    o.background = o.background || o.quit || !o.shot.empty() || re::background_mode("STARTOPIA_BACKGROUND");
    return o;
}

// The folder of the exe, with the separator.
std::string exe_folder() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    const std::string path = buf;
    return path.substr(0, path.find_last_of("\\/") + 1);
}

// -game, else the folder of the exe (copied into the installation), else the developer layout.
std::string game_folder(const std::string& given) {
    if (!given.empty()) return given;
    std::string dir = exe_folder();
    if (GetFileAttributesA((dir + "data").c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
    return ".local/game/app";
}

std::unique_ptr<Renderer> make_renderer(const std::string& kind, HWND hwnd) {
    if (kind != "gdi") {
        std::string why;
        if (auto d3d9 = make_d3d9_renderer(hwnd, &why)) return d3d9;
        if (kind == "d3d9") throw std::runtime_error(why);
        re::log_line("Direct3D 9 not usable (%s), using GDI", why.c_str());
    }
    return make_gdi_renderer(hwnd);
}

// %APPDATA%\re-startopia\profiles.txt: the installation folder is often not writable.
std::string default_profiles() {
    const char* base = std::getenv("APPDATA");
    if (!base) return "profiles.txt";
    const std::string folder = std::string(base) + "\\re-startopia";
    CreateDirectoryA(folder.c_str(), nullptr);
    return folder + "\\profiles.txt";
}

int run(const Options& o) {
    const std::string dir = game_folder(o.game);
    const bool menu = o.texture.empty() && !o.station, one_frame = o.quit || !o.shot.empty();
    Image picture = decode_dds(read_file(dir + "/data/Screens/backdrop texture.tga.ddt"));
    std::unique_ptr<StationPlay> station;
    if (o.station) {
        station = std::make_unique<StationPlay>(dir, o.station, o.outside, o.language);
        if (o.pause) station->escape();
    } else if (!menu)
        picture = decode_dds(read_file(dir + "/" + o.texture));

    // What the player saved (stored), and what counts now: the command line goes before it.
    const std::string ini = exe_folder() + "startopia.ini";
    Settings stored = o.background ? Settings() : load_settings(ini);
    Settings settings = stored;
    for (const auto& entry : o.settings) set(settings, entry.first, entry.second);
    const auto windowed_size = [&] {
        if (settings.width > 0 && settings.height > 0) return SIZE{settings.width, settings.height};
        // The game's own screens at a whole multiple of 640x480, else a texture.
        return menu || o.station ? start_window_size() : SIZE{1024, 768};
    };

    set_dpi_aware();
    const SIZE first = settings.window == WindowMode::kWindowed ? windowed_size() : start_window_size();
    Window window("RE Startopia", first.cx, first.cy, o.background);
    if (settings.window != WindowMode::kWindowed) window.set_mode(settings.window, settings.width, settings.height);
    const auto renderer = make_renderer(o.renderer, window.hwnd());
    re::log_line("renderer %s", renderer->name());

    std::unique_ptr<FrontEnd> front;
    bool loading = menu;  // the original's loading screen stands
    const auto client = [&] {
        RECT rc = {};
        GetClientRect(window.hwnd(), &rc);
        return SIZE{rc.right, rc.bottom};
    };
    // The station fills the window; the menus' ship is scaled with their buttons.
    const auto layout = [&] {
        const SIZE size = client();
        return make_layout(size.cx, size.cy, settings.ui_scale, settings.integer_scale, !station);
    };
    // The loading screen is a 4:3 picture: beside it the same picture blurred, or black.
    Image borders;
    const auto loading_frame = [&] {
        const SIZE size = client();
        Frame frame;
        const re::ViewRect view = re::fit_view(picture.w, picture.h, size.cx, size.cy, false);
        if (settings.blur_borders && (view.w < size.cx || view.h < size.cy)) {
            std::vector<uint32_t> blurred;
            re::make_backdrop(picture.px.data(), picture.w, picture.h, size.cx, size.cy, blurred);
            borders = Image(size.cx, size.cy);
            for (size_t i = 0; i < blurred.size() && i < borders.px.size(); ++i)
                borders.px[i] = blurred[i] | 0xFF000000u;
            frame.layers.push_back({&borders, {0, 0, size.cx, size.cy}});
        }
        frame.layers.push_back({&picture, view});
        return frame;
    };
    // Every few seconds of the station the log says how fast it runs: pictures a second and the milliseconds of
    // building the triangles against drawing them (which includes the wait for the screen).
    struct Pace {
        double building = 0, drawing = 0;
        int pictures = 0;
        DWORD since = GetTickCount();
    } pace;
    const auto draw = [&](Image* out) {
        const SIZE size = client();
        if (size.cx <= 0 || size.cy <= 0) return false;  // minimised
        if (!station) {
            if (front && !loading) return renderer->draw_frame(front->frame(layout()), out);
            if (menu) return renderer->draw_frame(loading_frame(), out);
            return renderer->draw(picture, re::fit_view(picture.w, picture.h, size.cx, size.cy, true), out);
        }
        const auto now = [] {
            LARGE_INTEGER t, f;
            QueryPerformanceCounter(&t);
            QueryPerformanceFrequency(&f);
            return 1000.0 * static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
        };
        // A single picture shows the models at the start of their animation.
        const double start = now();
        station->set_layout(layout());
        const Frame frame = station->view(one_frame ? 0 : station->seconds(), true);
        const double built = now();
        const bool ok = renderer->draw_frame(frame, out);
        pace.building += built - start;
        pace.drawing += now() - built;
        if (!one_frame && ++pace.pictures >= 120) {
            const DWORD t = GetTickCount();
            re::log_line("station: %.1f pictures a second, %.2f ms building %zu triangles, %.2f ms drawing",
                         pace.pictures * 1000.0 / (t - pace.since), pace.building / pace.pictures,
                         frame.triangles.size(), pace.drawing / pace.pictures);
            pace = Pace();
        }
        return ok;
    };

    if (menu) {
        picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
        window.pump();
        if (!one_frame) draw(nullptr);
        // A shot must not depend on what the player has saved.
        const std::string profiles = !o.profiles.empty() ? o.profiles : one_frame ? "" : default_profiles();
        front = std::make_unique<FrontEnd>(dir, o.language, profiles);
        if (!one_frame) front->set_animated(true);
        front->set_display(
            {static_cast<int>(settings.window), settings.width, settings.height, settings.ui_scale, display_sizes()});
        loading = false;
    }

    if (one_frame) {
        window.pump();
        Image shot;
        if (!draw(o.shot.empty() ? nullptr : &shot)) throw std::runtime_error("nothing was drawn");
        if (!o.shot.empty() && !write_bmp(o.shot, shot)) throw std::runtime_error("cannot write " + o.shot);
        return 0;
    }
    const auto save = [&] {
        if (!o.background && !save_settings(ini, stored)) re::log_line("cannot write %s", ini.c_str());
    };
    const auto toggle_target = [&] {
        return settings.window == WindowMode::kWindowed ? WindowMode::kBorderless : settings.window;
    };
    // Alt+Enter; full is what it leads to.
    WindowMode full = toggle_target();
    std::function<void()> toggled = [&] {
        settings.window = stored.window = window.mode();
        if (front) {
            DisplayChoice choice = front->display();
            choice.window = static_cast<int>(window.mode());
            front->set_display(std::move(choice));
        }
        save();
        InvalidateRect(window.hwnd(), nullptr, FALSE);
    };
    window.set_toggle(full, settings.width, settings.height, toggled);
    // The player changed window or interface under Options.
    const auto apply_choice = [&] {
        const DisplayChoice& choice = front->display();
        settings.window = stored.window = static_cast<WindowMode>(choice.window);
        settings.width = stored.width = choice.width;
        settings.height = stored.height = choice.height;
        settings.ui_scale = stored.ui_scale = choice.ui_scale;
        const bool windowed = settings.window == WindowMode::kWindowed;
        const SIZE size = windowed ? windowed_size() : SIZE{settings.width, settings.height};
        window.set_mode(settings.window, size.cx, size.cy);
        if (!windowed) full = settings.window;
        window.set_toggle(full, settings.width, settings.height, toggled);
        save();
    };

    Voice music, effect, speech;
    // The mission that runs, for Restart Mission. Quit Mission goes back to the choice of a mission; without menus
    // (-station) it ends the program.
    int running = o.station;
    std::function<void()> leave = [&] { window.close(); };
    const auto play = [&](const Input& input) {
        station->set_layout(layout());
        switch (input.kind) {
            case Input::Kind::kEscape:
                station->escape();
                break;
            case Input::Kind::kWheel:
                station->wheel += input.wheel;
                return;
            case Input::Kind::kChar:
                station->key(input.c);
                break;
            case Input::Kind::kCancel:
                station->cancel();
                break;
            default:
                station->point(input.x, input.y);
                if (input.kind == Input::Kind::kPress) station->press();
        }
        switch (station->take()) {
            case StationPlay::Choice::kRestart:
                station = std::make_unique<StationPlay>(dir, running, o.outside && running == o.station, o.language);
                renderer->forget_textures();
                break;
            // ponytail: the next mission is chosen in the menu, which is where "Next Level" leads for now.
            case StationPlay::Choice::kNextMission:
            case StationPlay::Choice::kQuitMission:
                leave();
                break;
            case StationPlay::Choice::kQuitGame:
                window.close();
                break;
            default:
                break;
        }
    };
    // The station is drawn as fast as the screen takes pictures (Present waits for it): the camera moves 24 times a
    // second, the pictures in between blend it. The menus draw when something changed.
    double menu_clock = 0;  // when the menu last moved on, 0 while it stands still
    const auto idle = [&] {
        window.confine(station && !station->paused() && settings.mouse_capture);
        if (!station) {
            if (!front || !front->animating()) {
                menu_clock = 0;
                return false;
            }
            LARGE_INTEGER t, f;
            QueryPerformanceCounter(&t);
            QueryPerformanceFrequency(&f);
            const double now = static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
            if (menu_clock == 0) menu_clock = now;
            // About 60 pictures a second; the GDI path does not wait for the screen.
            if (now - menu_clock < 1.0 / 60) {
                Sleep(1);
                return true;
            }
            front->advance(now - menu_clock);
            menu_clock = now;
            draw(nullptr);
            return true;
        }
        station->set_layout(layout());
        station->run(window.hwnd());
        draw(nullptr);
        // Speech over chime: each has its voice, the last of a kind wins.
        for (const std::string& file : station->take_sounds()) {
            if (o.background) continue;
            Voice& voice = file.find("/Speech/") != std::string::npos ? speech : effect;
            voice.play(decode_tfa(read_file(dir + "/" + file)), false);
        }
        return true;
    };
    if (station) {
        window.run([&] { draw(nullptr); }, play, idle);
        return 0;
    }
    if (!menu) {
        window.run([&] { draw(nullptr); });
        return 0;
    }
    // A background run stays silent, so nothing is loaded or opened for it.
    const std::string sfx = dir + "/data/sfx/";
    if (!o.background) music.play(decode_tfa(read_file(sfx + "music/menu.TFA")), true);
    const auto click = [&](Sound sound) {
        if (o.background || sound == Sound::kNone) return;
        const char* name = sound == Sound::kBack      ? "backbutton"
                           : sound == Sound::kForward ? "forwardbutton"
                                                      : "standardbutton";
        effect.play(decode_tfa(read_file(sfx + "hi/sfx/panel/frontend/" + name + ".TFA")), false);
    };
    leave = [&] {
        station.reset();
        renderer->forget_textures();
        window.confine(false);
        front->return_to_missions();
        if (!o.background) music.play(decode_tfa(read_file(sfx + "music/menu.TFA")), true);
        InvalidateRect(window.hwnd(), nullptr, FALSE);
    };
    window.run([&] { draw(nullptr); },
               [&](const Input& input) {
                   if (station) return play(input);
                   if (input.kind == Input::Kind::kEscape) return window.close();
                   // The wheel is for the station; a mission that did not load ignores everything.
                   if (front->started_mission() >= 0 || input.kind >= Input::Kind::kWheel) return;
                   const Layout at = layout();
                   const int x = at.scene_x(input.x), y = at.scene_y(input.y);
                   switch (input.kind) {
                       case Input::Kind::kMove:
                           front->move(x, y);
                           break;
                       case Input::Kind::kPress:
                           front->press(x, y);
                           break;
                       case Input::Kind::kRelease:
                           click(front->release(x, y));
                           break;
                       case Input::Kind::kChar:
                           front->type(input.c);
                           break;
                       default:
                           break;
                   }
                   if (front->quit()) {
                       window.close();
                       return;
                   }
                   if (front->take_display_change()) apply_choice();
                   if (front->started_mission() >= 0) {
                       const int mission = front->started_mission();
                       re::log_line("mission %02d chosen", mission);
                       music.stop();
                       // The loading screen stands while the station is read.
                       picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
                       loading = true;
                       InvalidateRect(window.hwnd(), nullptr, FALSE);
                       UpdateWindow(window.hwnd());
                       // ponytail: the tutorials need rooms that are not known yet; they stay at the loading screen.
                       try {
                           station = std::make_unique<StationPlay>(dir, mission, false, o.language);
                           running = mission;
                           loading = false;
                       } catch (const std::exception& e) {
                           re::log_line("mission %02d: %s", mission, e.what());
                       }
                   }
                   InvalidateRect(window.hwnd(), nullptr, FALSE);
               },
               idle);
    return 0;
}

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    re::limit_memory("STARTOPIA_MEM_MB", 1024);
    bool background = true;  // until the arguments say otherwise: no message box
    try {
        const Options o = parse(__argc, __argv);
        background = o.background;
        if (!background) re::log_open("startopia.log");
        return run(o);
    } catch (const std::exception& e) {
        re::log_line("error: %s", e.what());
        std::fprintf(stderr, "error: %s\n", e.what());
        if (!background) MessageBoxA(nullptr, e.what(), "RE Startopia", MB_ICONERROR);
        return 1;
    }
}
