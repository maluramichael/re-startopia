#include "model.h"

#include <cstring>

#include "platform/settings.h"

namespace startopia::launcher {

const std::vector<Field>& fields() {
    static const std::vector<Field> list = {
        {0, "game", "-game", Kind::kFolder, true, "Game folder", "", nullptr},
        {0, "language", "-language", Kind::kChoice, true, "Language", "English", nullptr},
        {0, "skip_intro", "-skipintro", Kind::kCheck, true, "Skip intro films", "1", nullptr},
        {0, "profiles", "-profiles", Kind::kText, true, "Profile list file", "", nullptr},
        {1, "window", "-mode", Kind::kChoice, true, "Window", "windowed",
         "windowed=Window|borderless=Borderless full screen|fullscreen=Full screen"},
        {1, "resolution", "-res", Kind::kChoice, true, "Resolution", "", nullptr},
        {1, "ui_scale", "-uiscale", Kind::kChoice, true, "Interface scale", "0",
         "0=Automatic|1=1x|2=2x|3=3x|4=4x|5=5x|6=6x"},
        {1, "integer_scale", "-integer", Kind::kToggle, true, "Whole-number scaling", "1", nullptr},
        {1, "borders", "-borders", Kind::kChoice, true, "Beside 4:3 pictures", "blur",
         "blur=Blurred picture|black=Black"},
        {1, "renderer", "-renderer", Kind::kChoice, true, "Renderer", "auto",
         "auto=Automatic|d3d9=Direct3D 9|gdi=Software (GDI)"},
        {2, "mouse_capture", nullptr, Kind::kToggle, true, "Keep the mouse in the window", "1", nullptr},
        {3, "station", "-station", Kind::kChoice, false, "Start in mission", "",
         "=From the menus|1=1|2=2|3=3|4=4|5=5|6=6|7=7|8=8|9=9|10=10|11=11 (mission 4)|12=12 (mission 5)"},
        {3, "outside", "-outside", Kind::kCheck, false, "Station seen from outside", "0", nullptr},
        {3, "pause", "-pause", Kind::kCheck, false, "Start paused", "0", nullptr},
        {3, "texture", "", Kind::kText, false, "Show only a texture", "", nullptr},
        {3, "shot", "-shot", Kind::kText, false, "Write one picture to", "", nullptr},
        {3, "quit", "-quit", Kind::kCheck, false, "Quit after one frame", "0", nullptr},
        {3, "background", "-background", Kind::kCheck, false, "Hidden and silent", "0", nullptr},
        {3, "playintro", "-playintro", Kind::kText, false, "Show so many seconds of each film", "", nullptr},
        {3, "credits", "-credits", Kind::kText, false, "Start with the credits at second", "", nullptr},
        {4, "autopilot", "-autopilot", Kind::kCheck, false, "Autopilot plays in this window", "0", nullptr},
        {4, "showcase", "-showcase", Kind::kCheck, false, "Showcase: watch the autopilot", "0", nullptr},
        {4, "showcase_window", "-showcase-window", Kind::kText, false, "Showcase window x,y,w,h", "", nullptr},
        {4, "showcase_speed", "-showcase-speed", Kind::kChoice, false, "Speed (showcase, video)", "",
         "=1x|2=2x|4=4x|8=8x|16=16x|32=32x|64=64x|128=128x|max=As fast as it can"},
        {4, "showcase_sound", "-showcase-sound", Kind::kCheck, false, "Showcase with sound (at 1x)", "0", nullptr},
        {4, "showcase_hold", "-showcase-hold", Kind::kCheck, false, "Keep the window at the end", "0", nullptr},
        {4, "showcase_record", "-showcase-record", Kind::kText, false, "Record the run to (.mp4)", "", nullptr},
    };
    return list;
}

std::vector<std::string> load(const std::string& ini) {
    std::vector<std::string> values;
    for (const Field& field : fields()) values.push_back(field.fallback);
    if (ini.empty()) return values;
    const auto lines = load_lines(ini);
    Settings display;  // the engine's own reading of its keys
    for (const auto& line : lines) set(display, line.first, line.second);
    const auto known = entries(display);
    for (size_t i = 0; i < fields().size(); ++i) {
        const Field& field = fields()[i];
        if (!field.remember) continue;
        if (std::strcmp(field.id, "resolution") == 0) {
            if (display.width > 0 && display.height > 0)
                values[i] = std::to_string(display.width) + "x" + std::to_string(display.height);
            continue;
        }
        bool engine_key = false;
        for (const auto& entry : known)
            if (entry.first == field.id) values[i] = entry.second, engine_key = true;
        if (!engine_key)
            for (const auto& line : lines)
                if (line.first == field.id) values[i] = line.second;
    }
    return values;
}

bool save(const std::string& ini, const std::vector<std::string>& values) {
    std::vector<std::pair<std::string, std::string>> lines;
    for (size_t i = 0; i < fields().size() && i < values.size(); ++i) {
        const Field& field = fields()[i];
        if (!field.remember) continue;
        if (std::strcmp(field.id, "resolution") != 0) {
            lines.emplace_back(field.id, values[i]);
            continue;
        }
        int width = 0, height = 0;
        parse_size(values[i], width, height);  // stays 0x0, the automatic size
        lines.emplace_back("width", std::to_string(width));
        lines.emplace_back("height", std::to_string(height));
    }
    return save_lines(ini, lines);
}

std::string arguments(const std::vector<std::string>& values) {
    std::string out;
    for (size_t i = 0; i < fields().size() && i < values.size(); ++i) {
        const Field& field = fields()[i];
        const std::string& value = values[i];
        if (!field.flag || value.empty()) continue;
        if (field.kind == Kind::kCheck) {
            if (value == "1") out += std::string(" ") + field.flag;
        } else if (field.flag[0] == '\0') {
            out += " " + quote(value);
        } else {
            out += std::string(" ") + field.flag + " " + quote(value);
        }
    }
    return out;
}

std::string quote(const std::string& value) {
    std::string out = "\"";
    size_t backslashes = 0;
    for (const char c : value) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        // Backslashes count double only in front of a quote.
        out.append(c == '"' ? backslashes * 2 + 1 : backslashes, '\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, '\\');
    return out + "\"";
}

std::string missing_file(const std::string& folder) {
    static const char* const kNeeded[] = {"data/Screens/backdrop texture.tga.ddt",
                                          "data/Screens/loading screen.tga",
                                          "data/JohnTestFont1.tga",
                                          "data/Avatar/avatar.SSM",
                                          "data/sfx/music/menu.TFA",
                                          "missions/01/mish01.txt"};
    for (const char* file : kNeeded) {
        WIN32_FILE_ATTRIBUTE_DATA found = {};
        if (!GetFileAttributesExA((folder + "/" + file).c_str(), GetFileExInfoStandard, &found) ||
            (found.nFileSizeLow == 0 && found.nFileSizeHigh == 0))
            return file;
    }
    return {};
}

std::string reg_get(HKEY root, const std::string& path, const char* name, REGSAM view) {
    HKEY key = nullptr;
    if (RegOpenKeyExA(root, path.c_str(), 0, KEY_READ | view, &key) != ERROR_SUCCESS) return {};
    char value[MAX_PATH] = {};
    DWORD size = sizeof(value) - 1, type = 0;
    const LONG read = RegQueryValueExA(key, name, nullptr, &type, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return read == ERROR_SUCCESS && type == REG_SZ ? value : "";
}

std::string trimmed(std::string path) {
    for (char& c : path)
        if (c == '/') c = '\\';
    while (!path.empty() && (path.back() == ' ' || path.back() == '"')) path.pop_back();
    while (!path.empty() && (path.front() == ' ' || path.front() == '"')) path.erase(0, 1);
    while (path.size() > 3 && path.back() == '\\') path.pop_back();
    return path;
}

// GOG is product 1207659100, Steam app 243040; both keep data and missions directly in the folder they register.
// ponytail: a Steam library without the uninstall entry needs "Browse..."; libraryfolders.vdf if that bites.
std::string shop_game(const std::string& test_key) {
    const HKEY root = test_key.empty() ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    const std::string below = test_key.empty() ? "SOFTWARE\\" : test_key + "\\";
    const std::string folders[] = {
        // A 32-bit program reads HKLM\SOFTWARE from WOW6432Node, where GOG writes; Steam writes the 64-bit view.
        reg_get(root, below + "GOG.com\\Games\\1207659100", "path"),
        reg_get(root, below + "Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 243040", "InstallLocation",
                KEY_WOW64_64KEY)};
    for (const std::string& folder : folders)
        if (!folder.empty() && game_found(trimmed(folder))) return trimmed(folder);
    return {};
}

}  // namespace startopia::launcher
