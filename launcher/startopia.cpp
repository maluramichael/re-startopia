#include "startopia.h"

#include <algorithm>
#include <cstdio>

#include <re/launcher/performance.h>

#include "game_check.h"
#include "platform/files.h"
#include "platform/settings.h"
#include "platform/window.h"

extern const unsigned char startopia_title[], startopia_lettering[], startopia_spine[], startopia_icon[];
extern const unsigned int startopia_title_size, startopia_lettering_size, startopia_spine_size, startopia_icon_size;

namespace startopia::launcher {

using namespace re::launcher;
namespace ui = re::launcher::ui;

namespace {

std::string digits_only(const std::string& label, const std::string& value) {
    return value.find_first_not_of("0123456789") == std::string::npos ? std::string()
                                                                      : label + ": digits only, or leave it empty.";
}

}  // namespace

Info info() {
    return {"re-startopia", "RE Startopia", STARTOPIA_VERSION, "STARTOPIA", {"startopia"}, true};
}

ui::Theme theme() {
    ui::Theme t;
    t.dark = ui::rgb(0x0A1020);  // the night of the icon
    t.light = ui::rgb(0xE6F6FF);
    t.main = ui::rgb(0x7EE0FF);  // its accent
    t.on_main = ui::rgb(0x0A1020);
    t.hot = ui::rgb(0xFFD02E);
    t.table = ui::rgb(0x0A1020);
    t.play = ui::rgb(0xE8352C);
    t.on_play = ui::rgb(0xFFFFFF);
    ui::decode_png(startopia_title, startopia_title_size, &t.title);
    ui::decode_png(startopia_lettering, startopia_lettering_size, &t.lettering);
    ui::decode_png(startopia_spine, startopia_spine_size, &t.spine);
    ui::decode_png(startopia_icon, startopia_icon_size, &t.icon);
    t.name = "StarTopia";
    t.folder_hint = "Choose the folder with data and missions.";
    t.piece_lines["autopilot"] = "Watch it play";
    return t;
}

void Launcher::declare() {
    texts.language = "en";  // the labels of this game have no other language, a mix of two reads badly
    IniSpec ini{"game", "startopia.ini"};
    ini.ansi = true;         // the engine reads it with the functions of Windows
    ini.beside_only = true;  // and reads no other place
    add_ini(ini);

    // startopia.ini has no sections: "key=value" lines, shared with the game's own options menu.
    const auto kept = [&](const char* page, Kind kind, const char* key, const char* label) -> Control& {
        return model.add(page, kind, key, label).stored("game", "", key);
    };
    const auto once = [&](const char* page, Kind kind, const char* id, const char* label) -> Control& {
        return model.add(page, kind, id, label);
    };

    model.add("", Kind::Path, "game_dir", "Game folder").stored("game", "", "game").as_switch("-data");

    model.add_page("game", "Game");
    kept("game", Kind::Choice, "language", "Language").with_default("English").as_switch("-language");
    kept("game", Kind::Check, "skip_intro", "Skip intro films").with_default("1").as_flag({"-skipintro"});
    Control& profiles = kept("game", Kind::Path, "profiles", "Profile list file");
    profiles.path_kind = PathKind::OpenFile;
    profiles.filter = "Text|*.txt";
    profiles.with_help("The players and their saved games. Empty: the list in your user folder.")
        .as_switch("-profiles");

    kept("game", Kind::Check, "cheats", "Teleporter for testers")
        .with_default("0")
        .with_help("In the game the menu key (F10) then offers a tab that takes you into every level.");

    model.add_page("picture", "Picture");
    kept("picture", Kind::Choice, "window", "Window")
        .with_choices({{"windowed", "Window"}, {"borderless", "Borderless full screen"}, {"fullscreen", "Full screen"}})
        .with_default("windowed")
        .as_switch("-mode");
    Control& resolution = model.add("picture", Kind::Choice, "resolution", "Resolution");
    resolution.editable = true;
    resolution.choices.push_back({"0x0", "Automatic"});
    for (const auto& size : display_sizes(false)) {
        const std::string text = std::to_string(size.first) + "x" + std::to_string(size.second);
        resolution.choices.push_back({text, text});
    }
    resolution.stored_size("game", "", "width", "height")
        .with_default("0x0")
        .as_switch("-res")
        .with_check([](const Model&, const std::string& v) {
            int width = 0, height = 0;  // as the engine reads it
            return v == "0x0" || startopia::parse_size(v, width, height)
                       ? std::string()
                       : "Resolution: width and height like 1920x1080.";
        });
    resolution.arg.none = "0x0";
    kept("picture", Kind::Choice, "ui_scale", "Interface scale")
        .with_choices(
            {{"0", "Automatic"}, {"1", "1x"}, {"2", "2x"}, {"3", "3x"}, {"4", "4x"}, {"5", "5x"}, {"6", "6x"}})
        .with_default("0")
        .as_switch("-uiscale");
    kept("picture", Kind::Check, "integer_scale", "Whole-number scaling")
        .with_default("1")
        .as_flag({"-integer", "1"}, {"-integer", "0"});
    kept("picture", Kind::Choice, "borders", "Beside 4:3 pictures")
        .with_choices({{"blur", "Blurred picture"}, {"black", "Black"}})
        .with_default("blur")
        .as_switch("-borders");
    Control& renderer = kept("picture", Kind::Choice, "renderer", "Renderer")
                            .with_choices({{"auto", "Automatic"}, {"gdi", "Software (GDI)"}})
                            .with_default("auto")
                            .as_switch("-renderer");
    // The game ends with an error when it is asked for the one of another system.
#ifdef _WIN32
    renderer.choices.push_back({"d3d9", "Direct3D 9"});
#else
    renderer.choices.push_back({"gl", "OpenGL"});
#endif

    add_performance_display(model, "picture", "game", "");

    model.add_page("sound", "Sound");
    for (const auto& [key, label] : {std::pair{"master_volume", "Master"}, std::pair{"music_volume", "Music"},
                                     std::pair{"sfx_volume", "Effects"}, std::pair{"voice_volume", "Voices"}})
        kept("sound", Kind::Slider, key, label).with_default("100").with_range(0, 100, 5);

    model.add_page("controls", "Controls");
    kept("controls", Kind::Check, "mouse_capture", "Keep the mouse in the window").with_default("1");
    Control& menu_key = kept("controls", Kind::Choice, "menu_key", "Key of the settings menu");
    for (int f = 1; f <= 12; ++f) menu_key.choices.push_back({"F" + std::to_string(f), "F" + std::to_string(f)});
    menu_key.with_default("F10").with_help("Opens the settings while you play.");
    once("controls", Kind::Message, "keys_note", "In the game")
        .with_default(
            "Cursor keys or the mouse at an edge move the camera, Insert, Delete and the wheel change its height, the "
            "middle button or right Ctrl looks around, r turns a blueprint, the right button drops it, Alt+Enter "
            "switches full screen, Ctrl+F11 the frame rate display, Esc pauses, F10 (or the key above) opens the "
            "settings.");

    model.add_page("autopilot", "Autopilot");
    once("autopilot", Kind::Message, "autopilot_note", "")
        .with_default(
            "The autopilot plays mission 1, or 2 to 10 if one is chosen under Workshop. In the showcase, + and - "
            "change the speed and Esc ends it. A video needs ffmpeg in PATH and takes no window.");
    once("autopilot", Kind::Check, "autopilot", "Autopilot plays in this window").as_flag({"-autopilot"});
    once("autopilot", Kind::Check, "showcase", "Showcase: watch the autopilot").as_flag({"-showcase"});
    once("autopilot", Kind::Text, "showcase_window", "Showcase window")
        .with_help("x,y,width,height of the window.")
        .as_switch("-showcase-window")
        .with_check([](const Model&, const std::string& v) {
            int x = 0, y = 0, w = 0, h = 0;
            char rest = 0;
            return v.empty() || (std::sscanf(v.c_str(), "%d,%d,%d,%d%c", &x, &y, &w, &h, &rest) == 4 && w > 0 && h > 0)
                       ? std::string()
                       : "Showcase window: x,y,width,height with commas.";
        });
    Control& speed = once("autopilot", Kind::Choice, "showcase_speed", "Speed (showcase, video)");
    for (const char* times : {"1", "2", "4", "8", "16", "32", "64", "128"})
        speed.choices.push_back({times, std::string(times) + "x"});
    speed.choices.push_back({"max", "As fast as it can"});
    speed.with_default("1").as_switch("-showcase-speed");
    speed.arg.none = "1";
    once("autopilot", Kind::Check, "showcase_sound", "Showcase with sound (at 1x)").as_flag({"-showcase-sound"});
    once("autopilot", Kind::Check, "showcase_hold", "Keep the window at the end").as_flag({"-showcase-hold"});
    once("autopilot", Kind::Check, "showcase_nomusic", "No music (for videos)").as_flag({"-showcase-nomusic"});
    Control& record = once("autopilot", Kind::Path, "showcase_record", "Record the run to");
    record.path_kind = PathKind::SaveFile;
    record.filter = "Video|*.mp4";
    record.as_switch("-showcase-record");

    // For one start only: passed to the game, never stored.
    model.add_page("workshop", "Workshop", true);
    Control& station = once("workshop", Kind::Choice, "station", "Start in mission");
    station.editable = true;
    station.with_choices({{"0", "Menus"},
                          {"1", "Mission 1"},
                          {"2", "Mission 2"},
                          {"3", "Mission 3"},
                          {"11", "Mission 4"},
                          {"12", "Mission 5"},
                          {"5", "Mission 6"},
                          {"6", "Mission 7"},
                          {"7", "Mission 8"},
                          {"8", "Mission 9"},
                          {"9", "Mission 10"}});
    station.with_default("0")
        .with_help("Or type the number of a folder under missions.")
        .as_switch("-station")
        .with_check([](const Model&, const std::string& v) { return digits_only("Start in mission", v); });
    station.arg.none = "0";
    const auto needs_mission = [](const Model& m) {
        const std::string mission = m.value("station");
        return mission.empty() || mission == "0" ? "Needs a mission to start in." : "";
    };
    once("workshop", Kind::Check, "outside", "Station seen from outside")
        .as_flag({"-outside"})
        .disabled_when(needs_mission);
    once("workshop", Kind::Check, "pause", "Start paused").as_flag({"-pause"}).disabled_when(needs_mission);
    once("workshop", Kind::Text, "texture", "Show only a texture")
        .with_help("A path in the game folder, data/... .ddt")
        .as_switch("");
    Control& shot = once("workshop", Kind::Path, "shot", "Write one picture to");
    shot.path_kind = PathKind::SaveFile;
    shot.filter = "Bitmap|*.bmp";
    shot.as_switch("-shot");
    once("workshop", Kind::Check, "quit", "Quit after one frame").as_flag({"-quit"});
    // A hidden game nothing ends would stay until the Task Manager ends it.
    once("workshop", Kind::Check, "background", "Hidden and silent")
        .as_flag({"-background"})
        .disabled_when([](const Model& m) {
            return m.checked("quit") || m.checked("autopilot") || m.checked("showcase") || !m.value("shot").empty() ||
                           !m.value("showcase_record").empty()
                       ? ""
                       : "Needs something that ends the run: one frame, a picture or the autopilot.";
        });
    once("workshop", Kind::Text, "playintro", "Seconds of each film")
        .with_help("Shows so many seconds of each film, 0: all of it.")
        .as_switch("-playintro")
        .with_check([](const Model&, const std::string& v) { return digits_only("Seconds of each film", v); });
    once("workshop", Kind::Text, "credits", "Credits from second")
        .with_help("Starts with the credits at this second.")
        .as_switch("-credits")
        .with_check([](const Model&, const std::string& v) { return digits_only("Credits from second", v); });
}

// The languages the installation brings.
void Launcher::loaded() {
    Control& language = *model.find("language");
    language.choices.clear();
    if (!folder().empty())
        for (const std::string& name : list_dir(join_path(folder(), "text"), true))
            language.choices.push_back({name, name});
    if (language.choices.empty()) language.choices.push_back({"English", "English"});
    // What the file says stays, also if this copy does not have it: the game then plays in English.
    for (const Choice& choice : language.choices)
        if (iequals(choice.value, language.value)) return;
    language.choices.push_back({language.value, language.value});
}

bool Launcher::launcher_switch(const std::string& name, const std::function<std::string()>& next) {
    if (name != "-shops") return false;
    shops_ = next();
    return true;
}

// The launcher's own folder, the developer layout beside .local/bin, then a GOG or Steam copy.
std::vector<std::string> Launcher::folder_candidates() {
    return {dir(), join_path(dir(), "app"), join_path(join_path(parent_dir(dir()), "game"), "app"),
            from_ansi(shop_game(shops_))};
}

FolderState Launcher::check_folder(const std::string& folder) {
    FolderState state = re::launcher::Launcher::check_folder(folder);
    if (!state.ok) return state;
    const std::string missing = re::launcher::missing_file(folder, game_files());
    if (!missing.empty()) return {false, Severity::Error, tr("Files missing: %1", {missing})};
    return state;
}

// The display keys as the engine reads them: a value it does not take shows as the default, not as a choice that would
// stop the game.
std::optional<std::string> Launcher::read_value(const Control& control, const IniFile& ini, const IniRef& ref) {
    std::optional<std::string> value = ini.get(ref.section, ref.key);
    if (!value) return value;
    Settings probe;
    if (control.size_pair) {
        // Both sides or none: the automatic size.
        const auto width = ini.get("", "width"), height = ini.get("", "height");
        const bool size = width && height && startopia::set(probe, "width", *width) &&
                          startopia::set(probe, "height", *height) && probe.width >= 320 && probe.height >= 200;
        return size ? value : std::string("0");
    }
    for (const auto& entry : entries(probe))
        if (entry.first == ref.key && !startopia::set(probe, ref.key, *value)) return std::nullopt;
    if (ref.key == "window" && *value == "window") return std::string("windowed");
    if (ref.key == "renderer" && std::none_of(control.choices.begin(), control.choices.end(),
                                              [&](const Choice& choice) { return choice.value == *value; }))
        return std::nullopt;
    return value;
}

// An unattended run waits for the game, which then has to end by itself: unseen, silent and after one frame.
RunResult Launcher::run_engine(const Run& r) {
    Run own = r;
    if (background()) own.args.insert(own.args.end(), {"-background", "-quit"});
    return re::launcher::run(own);
}

}  // namespace startopia::launcher
