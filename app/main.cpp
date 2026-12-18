// startopia.exe: shows one texture of the installed game.
//   startopia [-game <dir>] [-renderer d3d9|gdi|auto] [-background] [-quit] [-shot <file.bmp>] [texture]
// -shot and -quit draw one frame and end; both imply background mode. The texture path is relative to the game folder.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include <re/background.h>
#include <re/log.h>
#include <re/mem_limit.h>

#include "core/bytes.h"
#include "formats/dds.h"
#include "gfx/bmp.h"
#include "gfx/renderer.h"
#include "platform/window.h"

namespace {

using namespace startopia;

constexpr int kWidth = 1024, kHeight = 768;

struct Options {
    std::string game, renderer = "auto", shot, texture = "data/Screens/backdrop texture.tga.ddt";
    bool background = false, quit = false;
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

int run(const Options& o) {
    const Image texture = decode_dds(read_file(game_folder(o.game) + "/" + o.texture));
    Window window("RE Startopia", kWidth, kHeight, o.background);
    const auto renderer = make_renderer(o.renderer, window.hwnd());
    re::log_line("renderer %s, texture %s %dx%d", renderer->name(), o.texture.c_str(), texture.w, texture.h);

    Image shot;
    const auto draw = [&](Image* out) {
        RECT rc = {};
        GetClientRect(window.hwnd(), &rc);
        return renderer->draw(texture, re::fit_view(texture.w, texture.h, rc.right, rc.bottom, true), out);
    };
    if (o.quit || !o.shot.empty()) {
        window.pump();
        if (!draw(o.shot.empty() ? nullptr : &shot)) throw std::runtime_error("nothing was drawn");
        if (!o.shot.empty() && !write_bmp(o.shot, shot)) throw std::runtime_error("cannot write " + o.shot);
        return 0;
    }
    window.run([&] { draw(nullptr); });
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
