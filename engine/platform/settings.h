// The display settings of startopia.ini next to the exe: "key=value" lines. Writing keeps every other line.
#pragma once
#include <string>

namespace startopia {

enum class WindowMode { kWindowed, kBorderless, kFullscreen };

struct Settings {
    WindowMode window = WindowMode::kWindowed;
    int width = 0, height = 0;  // of the window or the display mode; 0: chosen by itself
    int ui_scale = 0;           // cap of the interface's factor, 0: as large as fits
    bool integer_scale = true;  // whole factors for the interface where they fit
    bool blur_borders = true;   // beside a 4:3 picture: the picture blurred, else black
    bool mouse_capture = true;  // the pointer stays in the window while a mission is played
};

// Sets one setting by its ini key: window (windowed|borderless|fullscreen), width, height, ui_scale, integer_scale,
// borders (blur|black), mouse_capture. false for an unknown key or a value that does not fit it.
bool set(Settings& settings, const std::string& key, const std::string& value);

// "1920x1080" into width and height. false if it is not that.
bool parse_size(const std::string& text, int& width, int& height);

// Defaults for what the file does not say or says wrongly; a missing file is all defaults.
Settings load_settings(const std::string& path);

// false if the file cannot be written.
bool save_settings(const std::string& path, const Settings& settings);

}  // namespace startopia
