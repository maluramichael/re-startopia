// startopia.exe: the game. Without a texture it starts into the menus, like the original.
//   startopia [-game <dir>] [-renderer d3d9|gdi|auto] [-language <name>] [-profiles <file>] [-skipintro]
//             [-background] [-quit] [-shot <file.bmp>] [-station <mission> [-outside] [-pause]]
//             [texture]
// -shot and -quit draw one frame and end; both imply background mode, which is silent. A texture path (relative to the
// game folder) shows that texture instead of the menus, -station the first segment of a mission, with -outside the
// whole station from outside, with -pause under the pause menu that Esc opens. In the station: cursor keys or the mouse
// at an edge move, Insert, Delete and the wheel change the height, the middle button or right Ctrl held looks around. A
// click beams a crate into the pattern buffer, puts it down or unpacks it; r turns the blueprint, the right button
// drops it. A plan of free size takes two corners, then bunks and a door and Accept; a click on the finished room
// furnishes it anew.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

#include <re/background.h>
#include <re/log.h>
#include <re/mem_limit.h>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tfa.h"
#include "formats/tga.h"
#include "gfx/bmp.h"
#include "gfx/renderer.h"
#include "menu/front_end.h"
#include "platform/audio.h"
#include "platform/window.h"
#include "station_play.h"
#include "world/station.h"

namespace {

using namespace startopia;

// The largest whole multiple of the game's 640x480 that fits on the desktop.
int window_scale() {
    RECT work = {};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    const int x = (work.right - work.left) / kScreenWidth, y = (work.bottom - work.top - 40) / kScreenHeight;
    const int scale = x < y ? x : y;
    return scale < 1 ? 1 : scale;
}

struct Options {
    std::string game, renderer = "auto", shot, texture, language = "English", profiles;
    bool background = false, quit = false;
    int station = 0;  // mission number, 0: none
    bool outside = false, pause = false;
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
        else if (a == "-skipintro")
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

// -game, else the folder of the exe (copied into the installation), else the developer layout.
std::string game_folder(const std::string& given) {
    if (!given.empty()) return given;
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string dir = buf;
    dir.erase(dir.find_last_of("\\/") + 1);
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

    const int scale = window_scale();
    const bool game = menu || o.station;  // the game's own 640x480, else a texture
    Window window("RE Startopia", game ? kScreenWidth * scale : 1024, game ? kScreenHeight * scale : 768, o.background);
    const auto renderer = make_renderer(o.renderer, window.hwnd());
    re::log_line("renderer %s", renderer->name());

    const auto view = [&] {
        RECT rc = {};
        GetClientRect(window.hwnd(), &rc);
        const int w = station ? kScreenWidth : picture.w, h = station ? kScreenHeight : picture.h;
        return re::fit_view(w, h, rc.right, rc.bottom, true);
    };
    // Every few seconds of the station the log says how fast it runs: pictures a second and the milliseconds of
    // building the triangles against drawing them (which includes the wait for the screen).
    struct Pace {
        double building = 0, drawing = 0;
        int pictures = 0;
        DWORD since = GetTickCount();
    } pace;
    const auto draw = [&](Image* out) {
        if (!station) return renderer->draw(picture, view(), out);
        const auto now = [] {
            LARGE_INTEGER t, f;
            QueryPerformanceCounter(&t);
            QueryPerformanceFrequency(&f);
            return 1000.0 * static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
        };
        // A single picture shows the models at the start of their animation.
        const double start = now();
        const std::vector<Triangle> triangles = station->view(one_frame ? 0 : station->seconds(), station->opened());
        const double built = now();
        const bool ok = renderer->draw_3d(triangles, view(), out);
        pace.building += built - start;
        pace.drawing += now() - built;
        if (!one_frame && ++pace.pictures >= 120) {
            const DWORD t = GetTickCount();
            re::log_line("station: %.1f pictures a second, %.2f ms building %zu triangles, %.2f ms drawing",
                         pace.pictures * 1000.0 / (t - pace.since), pace.building / pace.pictures, triangles.size(),
                         pace.drawing / pace.pictures);
            pace = Pace();
        }
        return ok;
    };
    const auto enter_station = [&] { window.show_pointer(); };

    std::unique_ptr<FrontEnd> front;
    if (menu) {
        // The original's loading screen stands while the menus are read.
        picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
        window.pump();
        if (!one_frame) draw(nullptr);
        // A shot must not depend on what the player has saved.
        const std::string profiles = !o.profiles.empty() ? o.profiles : one_frame ? "" : default_profiles();
        front = std::make_unique<FrontEnd>(dir, o.language, profiles);
        if (!one_frame) front->set_animated(true);
        front->draw(picture);
    }

    if (one_frame) {
        window.pump();
        Image shot;
        if (!draw(o.shot.empty() ? nullptr : &shot)) throw std::runtime_error("nothing was drawn");
        if (!o.shot.empty() && !write_bmp(o.shot, shot)) throw std::runtime_error("cannot write " + o.shot);
        return 0;
    }
    // A mouse position in pixels of the game's 640x480 picture.
    const auto in_picture = [&](const Input& input) {
        const re::ViewRect v = view();
        return POINT{v.w ? (input.x - v.x) * kScreenWidth / v.w : 0, v.h ? (input.y - v.y) * kScreenHeight / v.h : 0};
    };
    // The mission that runs, for Restart Mission. Quit Mission goes back to the choice of a mission; without menus
    // (-station) it ends the program.
    int running = o.station;
    std::function<void()> leave = [&] { window.close(); };
    const auto play = [&](const Input& input) {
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
            default: {
                const POINT p = in_picture(input);
                station->point(p.x, p.y);
                if (input.kind == Input::Kind::kPress) station->press();
            }
        }
        switch (station->take()) {
            case StationPlay::Choice::kRestart:
                station = std::make_unique<StationPlay>(dir, running, o.outside && running == o.station, o.language);
                break;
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
            front->draw(picture);
            draw(nullptr);
            return true;
        }
        station->run(window.hwnd(), view());
        draw(nullptr);
        return true;
    };
    if (station) {
        enter_station();
        window.run([&] { draw(nullptr); }, play, idle);
        return 0;
    }
    if (!menu) {
        window.run([&] { draw(nullptr); });
        return 0;
    }
    // A background run stays silent, so nothing is loaded or opened for it.
    Voice music, effect;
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
        window.show_pointer(false);
        front->return_to_missions();
        picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
        front->draw(picture);
        if (!o.background) music.play(decode_tfa(read_file(sfx + "music/menu.TFA")), true);
        InvalidateRect(window.hwnd(), nullptr, FALSE);
    };
    window.run([&] { draw(nullptr); },
               [&](const Input& input) {
                   if (station) return play(input);
                   if (input.kind == Input::Kind::kEscape) return window.close();
                   // The wheel is for the station; a mission that did not load ignores everything.
                   if (front->started_mission() >= 0 || input.kind >= Input::Kind::kWheel) return;
                   const POINT p = in_picture(input);
                   const int x = p.x, y = p.y;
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
                   if (front->started_mission() >= 0) {
                       const int mission = front->started_mission();
                       re::log_line("mission %02d chosen", mission);
                       music.stop();
                       // The loading screen stands while the station is read.
                       picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
                       InvalidateRect(window.hwnd(), nullptr, FALSE);
                       UpdateWindow(window.hwnd());
                       // ponytail: the tutorials need rooms that are not known yet; they stay at the loading screen.
                       try {
                           station = std::make_unique<StationPlay>(dir, mission, false, o.language);
                           running = mission;
                           enter_station();
                       } catch (const std::exception& e) {
                           re::log_line("mission %02d: %s", mission, e.what());
                       }
                   } else {
                       front->draw(picture);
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
