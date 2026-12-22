#include "options.h"

#include <windows.h>

#include <cstdlib>
#include <stdexcept>

#include <re/background.h>

#include "platform/settings.h"

namespace startopia {

Options parse(int argc, const char* const* argv) {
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
            o.skip_intro = true;  // there are no intro films yet; the switch of the original is accepted already
        else if (a == "-quit")
            o.quit = true;
        else if (a == "-background")
            o.background = true;
        else if (a == "-autopilot")
            o.autopilot = true;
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

std::string exe_folder() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    const std::string path = buf;
    return path.substr(0, path.find_last_of("\\/") + 1);
}

std::string game_folder(const std::string& given) {
    if (!given.empty()) return given;
    std::string dir = exe_folder();
    if (GetFileAttributesA((dir + "data").c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
    return ".local/game/app";
}

}  // namespace startopia
