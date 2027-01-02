#include "options.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <stdexcept>

#include <re/background.h>

#include "platform/files.h"
#include "platform/settings.h"

namespace startopia {
namespace {

// The switches that go to the settings, if startopia.ini would take their values.
bool is_setting(const std::string& a) {
    return a == "-mode" || a == "-uiscale" || a == "-integer" || a == "-borders" || a == "-res";
}

void add_setting(Options& o, const std::string& a, const std::string& value) {
    const std::string key = a == "-mode"      ? "window"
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
}

double seconds(const std::string& a, const std::string& value) {
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error(a + " takes a number of seconds");
    return std::atof(value.c_str());
}

void read_tile(Options& o, const std::string& a, const std::string& value) {
    char rest = 0;
    if (std::sscanf(value.c_str(), "%d,%d,%d,%d%c", &o.tile[0], &o.tile[1], &o.tile[2], &o.tile[3], &rest) != 4 ||
        o.tile[2] <= 0 || o.tile[3] <= 0)
        throw std::runtime_error(a + " takes x,y,width,height");
}

void read_speed(Options& o, const std::string& a, const std::string& value) {
    const bool number =
        !value.empty() && value.size() < 4 && value.find_first_not_of("0123456789") == std::string::npos;
    o.speed = number ? std::atoi(value.c_str()) : 0;
    if (value != "max" && (o.speed < 1 || o.speed > 128)) throw std::runtime_error(a + " takes 1 to 128 or max");
}

}  // namespace

bool hidden_run(int argc, const char* const* argv) {
    for (int i = 1; i < argc; ++i)
        for (const char* hides : {"-background", "-quit", "-shot"})
            if (std::strcmp(argv[i], hides) == 0) return true;
    return re::background_mode("STARTOPIA_BACKGROUND");
}

Options parse(int argc, const char* const* argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool has_value = i + 1 < argc;
        if ((a == "-data" || a == "-game") && has_value)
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
        else if (is_setting(a) && has_value) {
            add_setting(o, a, argv[++i]);
        } else if (a == "-skipintro")
            o.skip_intro = true;
        else if ((a == "-playintro" || a == "-credits") && has_value) {
            (a == "-credits" ? o.credits : o.play_intro) = seconds(a, argv[++i]);
        } else if (a == "-quit")
            o.quit = true;
        else if (a == "-background")
            o.background = true;
        else if (a == "-autopilot")
            o.autopilot = true;
        else if (a == "-showcase")
            o.showcase = true;
        else if (a == "-showcase-sound")
            o.showcase_sound = true;
        else if (a == "-showcase-hold")
            o.showcase_hold = true;
        else if (a == "-showcase-nomusic")
            o.showcase_nomusic = true;
        else if (a == "-showcase-record" && has_value)
            o.record = argv[++i];
        else if (a == "-showcase-window" && has_value) {
            read_tile(o, a, argv[++i]);
        } else if (a == "-showcase-speed" && has_value) {
            read_speed(o, a, argv[++i]);
        } else if (!a.empty() && a[0] != '-')
            o.texture = a;
        else
            throw std::runtime_error("unknown argument " + a);
    }
    if (o.renderer != "auto" && o.renderer != "d3d9" && o.renderer != "gl" && o.renderer != "gdi")
        throw std::runtime_error("-renderer takes d3d9, gl, gdi or auto");
    o.autopilot = o.autopilot || o.showcase || !o.record.empty();
    if (!o.record.empty()) o.showcase = false;  // the video has no window to watch
    if (o.showcase && o.showcase_sound) o.speed = 1;
    o.background = hidden_run(argc, argv);
    return o;
}

bool performance_allowed(const Options& o) {
    return !o.background && !o.quit && o.shot.empty() && !o.autopilot && o.record.empty();
}

std::string game_folder(const std::string& given, const std::string& beside) {
    if (!given.empty()) return given;
    std::string stored = ini_line(beside + "startopia.ini", "game");
    if (!stored.empty()) return stored;
    if (path_exists(beside + "data")) return beside;
    return ".local/game/app";
}

}  // namespace startopia
