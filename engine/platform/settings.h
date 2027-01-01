// The settings of startopia.ini next to the exe: "key=value" lines. Writing keeps every other line. The launcher keeps
// its own keys in the same file.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include <re/perf.h>

namespace startopia {

enum class WindowMode { kWindowed, kBorderless, kFullscreen };

struct Settings {
    WindowMode window = WindowMode::kWindowed;
    int width = 0, height = 0;  // of the window or the display mode; 0: chosen by itself
    int ui_scale = 0;           // cap of the interface's factor, 0: as large as fits
    bool integer_scale = true;  // whole factors for the interface where they fit
    bool blur_borders = true;   // beside a 4:3 picture: the picture blurred, else black
    bool mouse_capture = true;  // the pointer stays in the window while a mission is played
    re::perf::Level performance_display = re::perf::kDefaultLevel;   // frames per second, Ctrl+F11
    re::perf::Corner performance_corner = re::perf::kDefaultCorner;  // of the window, where it stands
    int master_volume = 100, music_volume = 100, sfx_volume = 100, voice_volume = 100;  // 0 to 100
};

// Sets one setting by its ini key: window (windowed|borderless|fullscreen), width, height, ui_scale, integer_scale,
// borders (blur|black), mouse_capture, performance_display (off|small|detailed), performance_corner, master_volume,
// music_volume, sfx_volume, voice_volume (0 to 100). false for an unknown key or a value that does not fit it.
bool set(Settings& settings, const std::string& key, const std::string& value);

// The factor of each kind of sound, 0 to 1, the master volume included.
struct Levels {
    float music, sfx, voice;
};
Levels levels(const Settings& settings);

// "1920x1080" into width and height. false if it is not that.
bool parse_size(const std::string& text, int& width, int& height);

// Key and value of every setting, as the file says them.
std::vector<std::pair<std::string, std::string>> entries(const Settings& settings);

// The "key=value" lines of a file, trimmed; a missing file has none.
std::vector<std::pair<std::string, std::string>> load_lines(const std::string& path);

// The value of the first line with this key, empty if there is none.
std::string ini_line(const std::string& path, const std::string& key);

// Sets these keys and keeps every other line. false if the file cannot be written.
bool save_lines(const std::string& path, std::vector<std::pair<std::string, std::string>> lines);

// Defaults for what the file does not say or says wrongly; a missing file is all defaults.
Settings load_settings(const std::string& path);

// false if the file cannot be written.
bool save_settings(const std::string& path, const Settings& settings);

}  // namespace startopia
