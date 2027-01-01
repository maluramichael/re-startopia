// startopia.exe: the game. Without a texture it starts into the menus, like the original.
//   startopia [-data <dir>] [-renderer d3d9|gdi|auto] [-language <name>] [-profiles <file>] [-skipintro]
//             [-playintro <s>]
//             [-mode window|borderless|fullscreen] [-res <w>x<h>] [-uiscale <n>] [-integer 0|1] [-borders blur|black]
//             [-background] [-quit] [-shot <file.bmp>] [-station <mission> [-outside] [-pause]]
//             [-autopilot] [-showcase [-showcase-window <x>,<y>,<w>,<h>] [-showcase-speed <1..128|max>]
//             [-showcase-sound] [-showcase-hold]] [-showcase-record <file.mp4>] [-showcase-nomusic] [texture]
// -data names the folder of the original (-game is the same); without it the key game of startopia.ini beside the exe.
// -shot and -quit draw one frame and end; both imply background mode, which is silent. A texture path (relative to the
// game folder) shows that texture instead of the menus, -station the first segment of a mission, with -outside the
// whole station from outside, with -pause under the pause menu that Esc opens. In the station: cursor keys or the mouse
// at an edge move, Insert, Delete and the wheel change the height, the middle button or right Ctrl held looks around. A
// click beams a crate into the pattern buffer, puts it down or unpacks it; r turns the blueprint, the right button
// drops it. A click sets the blueprint down, another takes it up again, Accept builds it. A plan of free size takes two
// corners; a click on an edge or corner resizes it, one inside moves it, and Accept goes on to bunks and a door, Accept
// again builds. The right button on a finished room of free size brings up its window with the button that furnishes it
// anew, on a closed bulkhead the button that opens the segment behind it. F10 opens the settings anywhere, and with
// cheats=1 in startopia.ini a teleporter into every level (menu/internal_menu.h); STARTOPIA_MENU_TEST lets a test use
// it in a hidden run (cheats: with the teleporter).
// -autopilot plays from the menus to the win screen of mission 1, or with -station another mission's, with the inputs
// of a player (autopilot.h), at the speed of the game; Esc ends it. With -background it runs as fast as it can, silent
// and unseen, -shot writes the last picture, and the exit code is 0 if the mission was won. Films play when
// skip_intro=0 in startopia.ini or -playintro is used; -skipintro skips them. Hidden runs without an explicit setting
// keep them skipped; runs that draw
// one picture and the autopilot leave them out. -playintro shows them in any run, each for so many seconds (0: to its
// end), and makes it an error if their sound is not played.
// -showcase is the autopilot to watch: a window that does not take the focus (at -showcase-window, outer pixels),
// silent without -showcase-sound, a caption with the step, + and - for the speed (not with sound), Esc ends it, and ten
// seconds after the end it closes unless -showcase-hold. -showcase-record films the same run unseen into an MP4 of
// 1920x1080 with sound (needs ffmpeg in PATH and Direct3D 9), -showcase-speed skips pictures. Neither touches
// startopia.ini. Window: startopia.ini beside the exe (platform/settings.h), the switches above go before it,
// unattended runs do not read it. Alt+Enter and Options of the main menu change it and write it.
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <re/background.h>
#include <re/log.h>
#include <re/mem_limit.h>
#include <re/perf.h>
#include <re/viewport.h>

#include "autopilot.h"
#include "core/bytes.h"
#include "core/clock.h"
#include "films.h"
#include "formats/dds.h"
#include "formats/tfa.h"
#include "formats/tga.h"
#include "gfx/bmp.h"
#include "gfx/layout.h"
#include "gfx/renderer.h"
#include "menu/credits.h"
#include "menu/front_end.h"
#include "menu/internal_menu.h"
#include "menu/opening.h"
#include "menu/own_text.h"
#include "options.h"
#include "platform/audio.h"
#include "platform/files.h"
#include "platform/pacer.h"
#include "platform/settings.h"
#include "platform/window.h"
#include "showcase.h"
#include "start_log.h"
#include "station_play.h"
#include "station_sound.h"
#include "world/station.h"

namespace {

using namespace startopia;

std::unique_ptr<Renderer> make_renderer(const std::string& kind, Window& window) {
    if (kind != "gdi") {
        std::string why;
        if (auto d3d9 = make_d3d9_renderer(window, &why)) return d3d9;
        if (kind == "d3d9") throw std::runtime_error(why);
        re::log_line("Direct3D 9 not usable (%s), drawing in software", why.c_str());
    }
    return make_gdi_renderer(window);
}

// In the player's folder: the installation is often not writable.
std::string default_profiles() {
    return user_folder() + "profiles.txt";
}

int run(const Options& o) {
    const std::string dir = game_folder(o.game, exe_folder());
    re::log_line("%s", log_head(dir).c_str());
    // A line before each step of the start: of a start that fails, the last one names it.
    const auto step = [](const char* name) { re::log_line("start: %s", name); };
    step("pictures");
    const std::string ini = exe_folder() + "startopia.ini";
    const bool filmed = !o.record.empty(), hidden = o.background || filmed;
    const bool keeps_ini = !hidden && !o.showcase;
    // A hidden showcase with sound still plays (into nothing, see Voice::play), so that it waits for speech as a seen
    // one.
    const bool silent = !filmed && (o.showcase ? !o.showcase_sound : o.background);
    std::string language = pick_language(dir, o.language, keeps_ini ? ini_line(ini, "language") : "");
    const bool menu = o.texture.empty() && !o.station, one_frame = (o.quit || !o.shot.empty()) && !o.autopilot;
    Image picture = decode_dds(read_file(dir + "/data/Screens/backdrop texture.tga.ddt"));
    std::unique_ptr<StationPlay> station;
    if (o.station) {
        station = std::make_unique<StationPlay>(dir, o.station, o.outside, language);
    } else if (!menu)
        picture = decode_dds(read_file(dir + "/" + o.texture));

    // What the player saved (stored), and what counts now: the command line goes before it.
    Settings stored = keeps_ini ? load_settings(ini) : Settings();
    Settings settings = stored;
    for (const auto& entry : o.settings) set(settings, entry.first, entry.second);
    // A tile or a video is a window, and neither holds the mouse.
    if (o.showcase || filmed) settings.window = WindowMode::kWindowed, settings.mouse_capture = false;
    const auto windowed_size = [&] {
        if (filmed) return WindowSize{Recording::kWidth, Recording::kHeight};
        if (settings.width > 0 && settings.height > 0) return WindowSize{settings.width, settings.height};
        if (o.autopilot) return WindowSize{1280, 720};  // the same clicks on every computer
        // The game's own screens at a whole multiple of 640x480, else a texture.
        return menu || o.station ? start_window_size(o.background) : WindowSize{1024, 768};
    };

    // What the F10 menu changes that is not one of the Settings.
    const auto kept_line = [&](const char* key, const std::string& otherwise) {
        const std::string line = keeps_ini ? ini_line(ini, key) : "";
        return line.empty() ? otherwise : line;
    };
    std::map<std::string, std::string> extra = {{"renderer", o.renderer},
                                                {"skip_intro", kept_line("skip_intro", hidden ? "0" : "1")},
                                                {"menu_key", kept_line("menu_key", "F10")}};
    if (o.renderer == "auto") extra["renderer"] = kept_line("renderer", "auto");
#ifndef _WIN32
    if (o.renderer == "auto" && extra["renderer"] == "d3d9") {
        re::log_line("Direct3D 9 is unavailable on this platform, treating startopia.ini renderer=d3d9 as auto");
        extra["renderer"] = "auto";
    }
#endif

    step("window");
    set_dpi_aware();
    const WindowSize first =
        settings.window == WindowMode::kWindowed ? windowed_size() : start_window_size(o.background);
    const Tile tile{o.tile[0], o.tile[1], o.tile[2], o.tile[3]};
    Window window("RE Startopia", first.w, first.h, hidden, o.showcase ? &tile : nullptr);
    if (settings.window != WindowMode::kWindowed) window.set_mode(settings.window, settings.width, settings.height);
    // Unset in every run but a test's: see the F10 menu below.
    const char* const menu_test = std::getenv("STARTOPIA_MENU_TEST");
    // Before the renderer, which draws it.
    re::perf::Display perf;
    perf.set_allowed(performance_allowed(o) || menu_test);
    const auto show_performance = [&] {
        perf.set_level(settings.performance_display);
        perf.set_corner(settings.performance_corner);
    };
    show_performance();
    // Only the graphics card draws the station in the video's full size.
    step("renderer");
    const std::string& asked = extra["renderer"];
    const auto renderer = make_renderer(filmed                              ? "d3d9"
                                        : asked == "d3d9" || asked == "gdi" ? asked
                                                                            : o.renderer,
                                        window);
    re::log_line("renderer %s", renderer->name());
    renderer->set_overlay(&perf);

    std::unique_ptr<FrontEnd> front;
    std::unique_ptr<InternalMenu> internal;  // behind F10
    bool froze = false;                      // it paused the mission
    bool jumped = false;                     // reached by its teleporter: a victory there opens nothing
    // While they run they stand in place of the menus.
    std::unique_ptr<Credits> credits;
    std::unique_ptr<CreditsOpening> opening;  // Arona's scene before the text, not in every language
    double credits_start = 0;
    Image credits_picture;
    const auto credits_time = [&] { return clock_seconds() - credits_start; };
    const auto opening_length = [&] { return opening ? opening->length() : 0; };
    const auto credits_frame = [&] {
        const WindowSize size = window.client_size();
        const double seconds = credits_time();
        Frame frame;
        if (seconds < opening_length()) {
            // It fills the window like the station.
            const Layout at = make_layout(size.w, size.h, 0, false, false);
            frame.scale = at.scale, frame.x = at.x, frame.y = at.y;
            frame.triangles = opening->scene(seconds);
            return frame;
        }
        const re::ViewRect view = re::fit_view(Credits::kWidth, Credits::kHeight, size.w, size.h, false);
        // Drawn in software: more than twice the original's size costs more than it shows.
        const int width = std::clamp(view.w, 1, 2 * Credits::kWidth);
        credits_picture = Image(width, std::max(1, width * Credits::kHeight / Credits::kWidth));
        credits->draw(seconds - opening_length(), credits_picture);
        frame.layers.push_back({&credits_picture, view});
        return frame;
    };
    bool loading = menu;  // the original's loading screen stands
    const auto client = [&] { return window.client_size(); };
    // The station fills the window; the menus' ship, the pause menu too, is scaled with their buttons.
    const auto in_menu = [&] { return !station || (station->paused() && !froze); };
    const auto layout = [&] {
        const WindowSize size = client();
        return make_layout(size.w, size.h, settings.ui_scale, settings.integer_scale, in_menu());
    };
    // The loading screen is a 4:3 picture: beside it the same picture blurred, or black.
    Image borders;
    const auto loading_frame = [&] {
        const WindowSize size = client();
        Frame frame;
        const re::ViewRect view = re::fit_view(picture.w, picture.h, size.w, size.h, false);
        if (settings.blur_borders && (view.w < size.w || view.h < size.h)) {
            std::vector<uint32_t> blurred;
            re::make_backdrop(picture.px.data(), picture.w, picture.h, size.w, size.h, blurred);
            borders = Image(size.w, size.h);
            for (size_t i = 0; i < blurred.size() && i < borders.px.size(); ++i)
                borders.px[i] = blurred[i] | 0xFF000000u;
            frame.layers.push_back({&borders, {0, 0, size.w, size.h}});
        }
        frame.layers.push_back({&picture, view});
        return frame;
    };
    // Every few seconds of the station the log says how fast it runs: pictures a second and the milliseconds of
    // building the triangles against drawing them (which includes the wait for the screen).
    struct Pace {
        double building = 0, drawing = 0;
        int pictures = 0;
        double since = clock_seconds();
    } pace;
    // Of -showcase and its video: the step of the autopilot.
    std::unique_ptr<Caption> caption;
    if (o.showcase || filmed) caption = std::make_unique<Caption>(dir);
    const auto place_internal = [&] {
        const WindowSize size = client();
        internal->set_view(size.w, size.h,
                           make_layout(size.w, size.h, settings.ui_scale, settings.integer_scale, true).ui);
    };
    const auto present = [&](Frame frame, Image* out) {
        if (caption) caption->draw(frame, client().w, client().h);
        if (internal) place_internal(), internal->draw(frame);
        return renderer->draw_frame(frame, out);
    };
    const auto draw = [&](Image* out) {
        const WindowSize size = client();
        if (size.w <= 0 || size.h <= 0) return false;  // minimised
        if (credits) return renderer->draw_frame(credits_frame(), out);
        if (!station) {
            if (front && !loading) return present(front->frame(layout()), out);
            if (menu) return present(loading_frame(), out);
            return renderer->draw(picture, re::fit_view(picture.w, picture.h, size.w, size.h, true), out);
        }
        if (station->paused() && !froze) return present(front->frame(layout()), out);
        const auto now = [] { return 1000 * clock_seconds(); };
        // A single picture shows the models at the start of their animation.
        const double start = now();
        station->set_layout(layout());
        const Frame frame = station->view(one_frame ? 0 : station->seconds(), true);
        const double built = now();
        const bool ok = present(frame, out);
        pace.building += built - start;
        pace.drawing += now() - built;
        if (!one_frame && ++pace.pictures >= 120) {
            const double t = clock_seconds();
            re::log_line("station: %.1f pictures a second, %.2f ms building %zu triangles, %.2f ms drawing",
                         pace.pictures / (t - pace.since), pace.building / pace.pictures, frame.triangles.size(),
                         pace.drawing / pace.pictures);
            pace = Pace();
        }
        return ok;
    };

    // The films' music is part of their sound.
    const std::string skip_intro = ini_line(ini, "skip_intro");
    const bool wants_films =
        !o.showcase_nomusic &&
        (o.play_intro >= 0 || (!o.skip_intro && (skip_intro == "0" || (skip_intro.empty() && !hidden)) && !one_frame &&
                               !o.autopilot && o.credits < 0));
    if (menu && wants_films) {
        step("films");
        std::vector<std::string> films;
        for (const std::string& film : intro_films()) films.push_back(dir + "/Intro/" + film);
        const bool heard = play_films(films, std::max(0.0, o.play_intro), window, *renderer, levels(settings).music);
        if (o.play_intro >= 0 && !heard) throw std::runtime_error("the sound of a film was not played");
        if (!window.is_open()) return 0;
        settings.window = stored.window = window.mode();  // Alt+Enter during a film
    }
    // -station has no menus before the mission, but the pause menu is one.
    if (menu || station) {
        step("menus");
        if (menu) {
            picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
            window.pump();
            if (!one_frame) draw(nullptr);
        }
        // A shot must not depend on what the player has saved.
        const std::string profiles = !o.profiles.empty()                 ? o.profiles
                                     : one_frame || o.autopilot || !menu ? ""
                                                                         : default_profiles();
        front = std::make_unique<FrontEnd>(dir, language, profiles);
        if (!one_frame) front->set_animated(true);
        front->set_display({static_cast<int>(settings.window), settings.width, settings.height, settings.ui_scale,
                            display_sizes(hidden), installed_languages(dir), !manual_file(dir).empty()});
        loading = false;
    }
    if (station && o.pause) {
        station->escape();
        front->pause(false, false);
    }

    const auto open_credits = [&](double from) {
        opening = nullptr;
        // Without its models the text still rolls.
        try {
            if (CreditsOpening::plays_in(language)) opening = std::make_unique<CreditsOpening>(dir);
        } catch (const std::exception& e) {
            re::log_line("no opening scene: %s", e.what());
        }
        credits = std::make_unique<Credits>(dir, language);
        credits_start = clock_seconds() - from;
    };
    if (menu && o.credits >= 0) open_credits(o.credits);

    if (one_frame) {
        window.pump();
        Image shot;
        if (!draw(o.shot.empty() ? nullptr : &shot)) throw std::runtime_error("nothing was drawn");
        if (!o.shot.empty() && !write_bmp(o.shot, shot)) throw std::runtime_error("cannot write " + o.shot);
        return 0;
    }
    const auto save = [&] {
        if (keeps_ini && !save_settings(ini, stored)) re::log_line("cannot write %s", ini.c_str());
    };
    const auto toggle_target = [&] {
        return settings.window == WindowMode::kWindowed ? WindowMode::kBorderless : settings.window;
    };
    // Alt+Enter; full is what it leads to.
    // Alt+Enter leads nowhere in a tile.
    WindowMode full = o.showcase || filmed ? WindowMode::kWindowed : toggle_target();
    std::function<void()> toggled = [&] {
        settings.window = stored.window = window.mode();
        if (front) {
            DisplayChoice choice = front->display();
            choice.window = static_cast<int>(window.mode());
            front->set_display(std::move(choice));
        }
        save();
        window.redraw();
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
        const WindowSize size = windowed ? windowed_size() : WindowSize{settings.width, settings.height};
        window.set_mode(settings.window, size.w, size.h);
        if (!windowed) full = settings.window;
        window.set_toggle(full, settings.width, settings.height, toggled);
        save();
    };

    step("sound");
    // The video, before the first sound, so that the voices play into it.
    std::unique_ptr<Recording> film;
    if (filmed) film = std::make_unique<Recording>(o.record, o.speed);
    double run_time = 0, speech_until = 0;  // of the autopilot's run, in seconds
    Voice music, effect, speech, hum;
    // All music of the program: menus, missions and credits.
    if (o.showcase_nomusic) music.mute(), re::log_line("no music (-showcase-nomusic)");
    std::string tune;  // what the music voice plays
    // In a mission the music voice plays the decks' tracks.
    StationSound station_sound(dir, music, static_cast<uint32_t>(static_cast<uint64_t>(clock_seconds() * 1000)),
                               filmed);
    // The player's volumes, also of what already sounds.
    const auto apply_volumes = [&] {
        const Levels now = levels(settings);
        music.set_level(now.music), speech.set_level(now.voice);
        effect.set_level(now.sfx), hum.set_level(now.sfx), station_sound.set_level(now.sfx);
    };
    apply_volumes();
    // The mission that runs, for Restart Mission. Quit Mission goes back to the choice of a mission; without menus
    // (-station) it ends the program.
    int running = o.station;
    std::function<void(bool to_main)> leave = [&](bool) { window.close(); };
    // The saved games lie beside the profiles; without menus (-station) in the player's folder, which a hidden run and
    // the autopilot neither read nor write.
    if (front && !menu && !o.background && !o.autopilot) front->keep_saves_in(user_folder());
    // Puts a mission in place of what runs. Throws if it cannot be played, and leaves that as it is.
    const auto begin = [&](int mission) {
        // A sandbox is played by the rules of the menu; Restart keeps those of the game.
        SandboxSettings rules;
        if (station && station->mission == mission)
            rules = station->sandbox;
        else if (front)
            rules = front->rules();
        station = std::make_unique<StationPlay>(dir, mission, o.outside && mission == o.station, language, std::nullopt,
                                                rules);
        running = mission;
        renderer->forget_textures();
    };
    // The saved game the menu has chosen, whatever mission it is of.
    const auto load_saved = [&] {
        station = StationPlay::load(dir, read_file(front->chosen_save()), language);
        station->panel.note("general_Loaded");
        running = station->mission;
        froze = jumped = false;
        renderer->forget_textures();
    };
    const std::string sfx = dir + "/data/sfx/";
    const auto click = [&](Sound sound) {
        if (silent || sound == Sound::kNone) return;
        const char* name = sound == Sound::kBack      ? "backbutton"
                           : sound == Sound::kForward ? "forwardbutton"
                                                      : "standardbutton";
        effect.play(load_sound(sfx + "hi/sfx/panel/frontend/" + name + ".TFA"), false);
    };
    const auto play_music = [&](const char* name) {
        // A background run stays silent, so nothing is loaded or opened for it.
        station_sound.leave();
        tune = name;
        if (!silent) music.play(load_sound(sfx + "music/" + name + ".TFA"), true);
        music.set_volume(kMusicVolume);
    };
    size_t next_cue = 0;  // of the opening
    const auto play_cue = [&](const CreditsOpening::Cue& cue) {
        using Cue = CreditsOpening::Cue;
        Voice& voice = cue.voice == Cue::kSpeech ? speech : cue.voice == Cue::kPort ? effect : hum;
        if (!o.background) voice.play(load_sound(dir + "/" + cue.file), cue.loop);
    };
    // The music of the credits, or what is heard in the opening at that moment.
    const auto start_credits_sound = [&] {
        next_cue = 0;
        const double seconds = credits_time();
        if (seconds >= opening_length()) return play_music("credits");
        if (!o.background && !tune.empty() && seconds < opening->risen()) {
            music.play(faded(load_sound(sfx + "music/" + tune + ".TFA"), music.played(), opening->risen() - seconds),
                       false);
            music.set_volume(kMusicVolume);
        } else {
            music.stop();
        }
        tune.clear();
        // Of what is past only the loops still sound.
        for (; next_cue < opening->cues().size() && opening->cues()[next_cue].at < seconds; ++next_cue) {
            const CreditsOpening::Cue& cue = opening->cues()[next_cue];
            if (cue.loop)
                play_cue(cue);
            else if (cue.voice == CreditsOpening::Cue::kPort)
                effect.stop();
        }
    };
    const auto end_opening = [&] {
        hum.stop(), effect.stop(), speech.stop();
        opening = nullptr;
        renderer->forget_textures();
    };
    const auto sound_opening = [&] {
        const double seconds = credits_time();
        for (; next_cue < opening->cues().size() && opening->cues()[next_cue].at <= seconds; ++next_cue)
            play_cue(opening->cues()[next_cue]);
        if (seconds < opening->length()) return;
        credits_start += opening->length();
        end_opening();
        play_music("credits");
    };
    const auto roll_credits = [&] {
        // Without its files there is nothing to show, and the menu stays.
        try {
            open_credits(0);
            start_credits_sound();
        } catch (const std::exception& e) {
            opening = nullptr;
            credits = nullptr;
            re::log_line("no credits: %s", e.what());
        }
    };
    const auto end_credits = [&] {
        if (opening) end_opening();
        credits = nullptr;
        // A hidden run that was started for them is over.
        if (o.background) return window.close();
        play_music("menu");
        window.redraw();
    };
    // Mouse and keys on the menus' ship.
    const auto front_input = [&](const Input& input) {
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
            case Input::Kind::kWheel:
                front->wheel(input.wheel);
                break;
            default:
                break;
        }
        if (front->take_display_change()) apply_choice();
        if (front->take_language_change()) {
            language = front->language();
            if (internal) internal->set_levels(front->levels());
            if (keeps_ini && !save_lines(ini, {{"language", language}})) re::log_line("cannot write %s", ini.c_str());
        }
        if (front->take_manual() && !open_document(manual_file(dir)))
            re::log_line("nothing opens %s", manual_file(dir).c_str());
        if (front->take_credits()) roll_credits();
    };
    const auto paused_input = [&](const Input& input) {
        if (input.kind == Input::Kind::kEscape)
            front->escape();
        else
            front_input(input);
        switch (front->take_pause()) {
            case PauseChoice::kResume:
                station->escape();
                break;
            case PauseChoice::kSave:
                // The menu stays open if it did not work.
                if (write_file(front->chosen_save(), station->save())) {
                    station->escape();
                    station->panel.note("general_Saved");
                } else {
                    re::log_line("cannot write %s", front->chosen_save().c_str());
                }
                break;
            case PauseChoice::kLoad:
                try {
                    load_saved();
                } catch (const std::exception& e) {
                    re::log_line("%s: %s", front->chosen_save().c_str(), e.what());
                    front->load_failed();
                }
                break;
            case PauseChoice::kQuitMission:
                leave(true);
                break;
            case PauseChoice::kQuitGame:
                window.close();
                break;
            default:
                break;
        }
        window.redraw();
    };
    const auto play = [&](const Input& input) {
        if (station->paused()) return paused_input(input);
        station->set_layout(layout());
        switch (input.kind) {
            case Input::Kind::kEscape: {
                const bool saving = front->keeps_saves() && !station->exterior;
                station->escape();
                front->pause(saving, saving);
                const Pointer p = window.pointer();
                front->move(layout().scene_x(p.x), layout().scene_y(p.y));
                window.redraw();
                return;
            }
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
                if (input.kind == Input::Kind::kRelease) station->release();
        }
        const StationPlay::Choice choice = station->take();
        // The victory in the last mission leads to the credits (0x58EC10), and they to the main menu.
        if ((choice == StationPlay::Choice::kNextMission || choice == StationPlay::Choice::kQuitMission) && menu &&
            ends_campaign(running) && station->script.result() == MissionRun::Result::kWon) {
            leave(true);
            tune.clear();  // the menu's music has not been heard yet, so there is nothing to fade
            return roll_credits();
        }
        switch (choice) {
            case StationPlay::Choice::kRestart:
                begin(running);
                break;
            case StationPlay::Choice::kNextMission:
                // After the last one that can be played, back to the choice of a mission.
                if (const int next = next_mission(running))
                    begin(next);
                else
                    leave(false);
                break;
            case StationPlay::Choice::kQuitMission:
                leave(running == kSandboxMission);
                break;
            default:
                break;
        }
    };
    // The station is drawn as fast as the screen takes pictures (Present waits for it): the camera moves 24 times a
    // second, the pictures in between blend it. The menus draw when something changed.
    double menu_clock = 0;  // when the menu last moved on, 0 while it stands still
    Pacer pacer;            // of the menus and the credits
    // Speech over chime: each has its voice, the last of a kind wins.
    const auto sound_station = [&] {
        for (const std::string& file : station->take_sounds()) {
            if (silent) continue;
            const bool spoken = file.find("/Speech/") != std::string::npos;
            Audio sound = load_sound(dir + "/" + file);
            if (spoken && sound.rate > 0 && sound.channels > 0)
                speech_until = run_time + static_cast<double>(sound.samples.size()) / sound.channels / sound.rate;
            (spoken ? speech : effect).play(std::move(sound), false);
        }
        if (!silent) station_sound.update(*station, filmed ? film->seconds() : clock_seconds());
    };
    // The next mission is open from the moment of the victory, however its screen is left.
    const auto note_victory = [&] {
        if (front && !jumped && station->script.result() == MissionRun::Result::kWon) front->won(running);
    };
    // The F10 menu (menu/internal_menu.h). Unseen it stays shut, as nobody could close it; a test may ask for it.
    const auto say = [&](const std::string& line) {
        re::log_line("%s", line.c_str());
        if (!menu_test) return;
        std::fprintf(stderr, "%s\n", line.c_str());
        std::fflush(stderr);
    };
    if (front && !o.autopilot && (!hidden || menu_test)) {
        InternalMenu::Choices choices{front->levels(), installed_languages(dir), display_sizes(hidden)};
        internal = std::make_unique<InternalMenu>(dir, std::move(choices), [&] {
            std::map<std::string, std::string> now = extra;
            for (const auto& entry : entries(settings)) now[entry.first] = entry.second;
            now["language"] = language;
            return now;
        });
        internal->set_developer(menu_test ? std::string(menu_test) == "cheats" : kept_line("cheats", "0") == "1");
    }
    const auto apply_menu = [&](const std::vector<std::pair<std::string, std::string>>& changes) {
        bool resized = false;
        std::vector<std::pair<std::string, std::string>> lines;
        for (const auto& [key, word] : changes) {
            if (set(settings, key, word)) {
                set(stored, key, word);
                resized = resized || key == "window" || key == "width" || key == "height" || key == "ui_scale";
                continue;
            }
            if (key == "language") {
                language = word;
                front->set_language(word);
                internal->set_levels(front->levels());
            } else {
                extra[key] = word;
            }
            lines.emplace_back(key, word);
        }
        if (keeps_ini && !lines.empty() && !save_lines(ini, lines)) re::log_line("cannot write %s", ini.c_str());
        show_performance();
        apply_volumes();
        if (!resized) {
            save();
            return;
        }
        DisplayChoice choice = front->display();
        choice.window = static_cast<int>(settings.window);
        choice.width = settings.width, choice.height = settings.height, choice.ui_scale = settings.ui_scale;
        front->set_display(std::move(choice));
        apply_choice();
    };
    const auto teleport = [&](const InternalMenu::Jump& to) {
        music.stop(), speech.stop(), effect.stop();
        front->return_to_main();
        station.reset();
        renderer->forget_textures();
        window.confine(false);
        froze = false;
        picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
        loading = true;
        window.redraw_now();
        try {
            begin(to.folder);
            if (to.everything) station->give_everything();
            jumped = true;
            loading = false;
            say("teleporter: mission " + std::to_string(to.folder) + " runs, energy " +
                std::to_string(station->world.energy.stored));
        } catch (const std::exception& e) {
            say("teleporter: mission " + std::to_string(to.folder) + ": " + e.what());
            loading = false;
            leave(false);
        }
    };
    // True: Ctrl+F11, the next level of the performance display; the game does not see the key.
    const auto perf_key = [&](const Input& input) {
        if (input.kind != Input::Kind::kKey || input.repeat || !perf.key(input.key, input.ctrl)) return false;
        settings.performance_display = stored.performance_display = perf.level();
        save();
        say(std::string("performance display: ") + re::perf::kLevelNames[static_cast<int>(perf.level())]);
        window.redraw();
        return true;
    };
    // True: the input was for the F10 menu.
    const auto taken = [&](const Input& input) {
        if (!internal || credits) return false;
        const bool was_open = internal->is_open();
        const std::string before = internal->selected();
        internal->set_in_mission(station != nullptr);
        place_internal();
        if (!internal->input(input)) return false;
        // The game's own pointer under the menu goes along with the menu's.
        if (input.kind == Input::Kind::kMove) {
            if (froze)
                station->point(input.x, input.y);
            else
                front->move(layout().scene_x(input.x), layout().scene_y(input.y));
        }
        if (internal->is_open() && internal->selected() != before) say("menu: " + internal->selected());
        apply_menu(internal->take_changes());
        // The mission stands still behind it.
        if (!was_open && internal->is_open() && station && !station->paused()) station->escape(), froze = true;
        if (!internal->is_open() && froze) station->escape(), froze = false;
        if (was_open != internal->is_open() && station)
            say(std::string("menu: ") + (was_open ? "closed" : "open") + ", round " +
                std::to_string(station->world.round()));
        if (const auto to = internal->take_jump()) teleport(*to);
        menu_clock = 0;
        window.redraw();
        return true;
    };
    const auto idle = [&] {
        if (internal && internal->is_open()) {
            window.confine(false);
            return false;
        }
        window.confine(!in_menu() && settings.mouse_capture);
        if (credits) {
            if (opening) sound_opening();
            if (credits_time() >= opening_length() + credits->length()) {
                end_credits();
                return true;
            }
            pacer.wait();
            draw(nullptr);
            return true;
        }
        // The pause menu draws all the time: its title blinks.
        if (in_menu()) {
            // With the performance display on they are drawn all the time, else its numbers stand still.
            if (!station && perf.level() == re::perf::Level::Off && (!front || !front->animating())) {
                menu_clock = 0;
                return false;
            }
            pacer.wait();
            const double now = clock_seconds();
            if (menu_clock == 0) menu_clock = now;
            front->advance(now - menu_clock);
            menu_clock = now;
            draw(nullptr);
            return true;
        }
        station->set_layout(layout());
        station->run(window);
        note_victory();
        draw(nullptr);
        sound_station();
        return true;
    };
    // The window's loop with the player's inputs, or with the autopilot's in their place.
    const auto loop = [&](const std::function<void(const Input&)>& handle) {
        step("done");
        const auto paint = [&] { draw(nullptr); };
        if (!o.autopilot) {
            if (internal) say("menu: ready");  // a test posts its keys from now on
            window.run(
                paint,
                [&](const Input& input) {
                    if (!perf_key(input) && !taken(input) && input.kind < Input::Kind::kKey) handle(input);
                },
                idle);
            return 0;
        }
        Autopilot pilot(handle);
        constexpr double kPicture = 1.0 / Autopilot::kFramesPerSecond;
        constexpr double kShownAtEnd = 10, kFilmedAtEnd = 5;  // seconds the end of a run stays
        // The first menu of a run to look at stands a moment before the autopilot takes it.
        const long long lead = o.showcase || filmed ? 2 * Autopilot::kFramesPerSecond : 0;
        const StationPlay* flown = nullptr;
        long long pictures = 0, total = 0;  // of the station that is flown, and of the run
        int speed = o.speed;                // of -showcase, 0: as fast as it can
        double next = clock_seconds(), next_draw = 0, ended = -1;
        const auto label = [&] {
            std::string text = pilot.step();
            const int number = station ? mission_number(station->mission) : 0;
            if (station) text = "Mission " + std::to_string(number) + ": " + text;
            if (pilot.finished())
                text = pilot.failure().empty() ? "Mission " + std::to_string(number) + " won"
                                               : "Gave up: " + pilot.failure();
            // The autopilot has no cheats to count.
            if (o.showcase)
                text = (pilot.finished() ? "finished, " : "") + text + "   help 0   " +
                       (speed ? std::to_string(speed) + "x" : std::string("max"));
            caption->set(text);
        };
        const auto last_shot = [&] {
            Image shot;
            if (!o.shot.empty() && (!draw(&shot) || !write_bmp(o.shot, shot)))
                re::log_line("cannot write %s", o.shot.c_str());
        };
        const auto fly = [&] {
            if (pilot.finished() && !o.showcase && !filmed) return idle();
            run_time = filmed ? film->seconds() : static_cast<double>(total) * kPicture;
            ++total;
            if (!station) {
                if (front->animating()) front->advance(kPicture);
                if (total > lead && !pilot.finished()) pilot.menu(*front, layout());
            } else {
                if (flown != station.get()) {
                    flown = station.get(), pictures = 0;
                    // STARTOPIA_SEED plays the same run again.
                    re::log_line("autopilot: level seed %u", station->level_seed);
                    std::fprintf(stderr, "autopilot: level seed %u\n", station->level_seed);
                    std::fflush(stderr);
                }
                if (!station->keys) station->keys = CameraInput();
                // Half a picture on, so that the tick is due whatever the rounding.
                station->clock = (static_cast<double>(++pictures) + 0.5) * kPicture;
                station->set_layout(layout());
                station->run(window);
                note_victory();
                station->settle(*station->clock);
                sound_station();
                // In a video that skips pictures, speech would hold the run back many times as long.
                pilot.listen(run_time < speech_until && (!filmed || o.speed == 1));
                station->keys = pilot.station(*station);
            }
            if (caption) label();
            if (filmed) {
                if (film->due()) {
                    Image shot;
                    // A lost device (a screen saver) comes back: the run waits for it, else the video has a hole.
                    for (int tries = 0; !draw(&shot); ++tries) {
                        if (tries == 600 || !window.is_open()) throw std::runtime_error("nothing can be drawn");
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        window.pump();
                    }
                    if (shot.w != Recording::kWidth || shot.h != Recording::kHeight)
                        throw std::runtime_error("the window has not the size of the video");
                    film->add(shot);
                }
            } else if (o.showcase || !o.background) {
                // Above 2x not every picture is drawn, else drawing holds the run back: after one, at least twice the
                // time it took passes before the next.
                const bool every = !o.showcase || (!o.background && (speed == 1 || speed == 2));
                if (every || clock_seconds() >= next_draw) {
                    const double before = clock_seconds();
                    draw(nullptr);
                    const double now = clock_seconds();
                    next_draw = now + std::min(0.25, std::max(0.007, 2 * (now - before)));
                }
                if (speed) {
                    next += kPicture / speed;
                    const double early = next - clock_seconds();
                    if (early > 0 && !o.background)
                        std::this_thread::sleep_for(std::chrono::duration<double>(early));
                    else if (early < -0.5)
                        next = clock_seconds();
                }
            }
            if (!pilot.finished()) return true;
            if (!o.showcase && !filmed) {
                if (station) station->release_clock();
                if (o.background) {
                    if (station) last_shot();
                    window.close();
                }
                return true;
            }
            const double now = filmed ? film->seconds() : clock_seconds();
            if (ended < 0) {
                ended = now;
                speed = 1;
                // How long the run is at 1x, also if pictures were skipped or it was not waited for.
                re::log_line("autopilot: %.0f s of the run", total * kPicture);
                std::fprintf(stderr, "autopilot: %.0f s of the run\n", total * kPicture);
                if (filmed) film->slow_down();
            } else if (now - ended >= (filmed ? kFilmedAtEnd : kShownAtEnd) && !o.showcase_hold) {
                if (filmed)
                    film->finish();
                else
                    last_shot();
                window.close();
            }
            return true;
        };
        // While it plays, the player's hands are off: only Esc ends it, and + and - change the speed of -showcase.
        window.run(
            paint,
            [&](const Input& input) {
                if (input.kind >= Input::Kind::kKey) return;
                if (pilot.finished() && !o.showcase && !filmed) return handle(input);
                if (input.kind == Input::Kind::kEscape) window.close();
                const bool faster = input.c == '+';
                if (o.showcase && !o.showcase_sound && input.kind == Input::Kind::kChar && (faster || input.c == '-')) {
                    speed = next_speed(speed, faster);
                    next = clock_seconds();
                }
            },
            fly);
        // A video that was closed early is kept as far as it got (the recording finishes it).
        return pilot.finished() && pilot.failure().empty() ? 0 : 1;
    };
    if (station) return loop(play);
    if (!menu) {
        window.run([&] { draw(nullptr); });
        return 0;
    }
    if (credits)
        start_credits_sound();
    else
        play_music("menu");
    leave = [&](bool to_main) {
        station.reset();
        froze = jumped = false;
        renderer->forget_textures();
        window.confine(false);
        if (front->profile().empty())
            front->return_to_profiles();
        else if (to_main)
            front->return_to_main();
        else
            front->return_to_missions();
        play_music("menu");
        window.redraw();
    };
    return loop([&](const Input& input) {
        if (station) return play(input);
        if (credits) {
            // Only Esc leaves the opening, as in the original.
            if (opening ? input.kind == Input::Kind::kEscape : leaves_film(input)) end_credits();
            return;
        }
        if (input.kind == Input::Kind::kEscape) return window.close();
        // A mission that did not load ignores everything.
        if (front->started_mission() >= 0 || input.kind > Input::Kind::kWheel) return;
        front_input(input);
        if (front->quit()) {
            window.close();
            return;
        }
        if (front->started_mission() >= 0) {
            const int mission = front->started_mission();
            re::log_line("%s", front->from_save() ? front->chosen_save().c_str()
                                                  : ("mission " + std::to_string(mission) + " chosen").c_str());
            music.stop();
            // The loading screen stands while the station is read.
            picture = decode_tga(read_file(dir + "/data/Screens/loading screen.tga"));
            loading = true;
            window.redraw_now();
            // As with a damaged saved game, the player is back at the missions.
            try {
                jumped = false;
                if (front->from_save())
                    load_saved();
                else
                    begin(mission);
                loading = false;
            } catch (const std::exception& e) {
                re::log_line("mission %02d: %s", mission, e.what());
                loading = false;
                leave(false);
            }
        }
        window.redraw();
    });
}

// Into the log, and in front of the player unless nobody watches.
int fail(const std::string& why, bool hidden) {
    re::log_line("error: %s", why.c_str());
    std::fprintf(stderr, "error: %s\n", why.c_str());
    if (!hidden) show_error(why.c_str());
    return 1;
}

int start(int argc, const char* const* argv) {
    const bool hidden = hidden_run(argc, argv);
    // STARTOPIA_LOG names another file, also for a hidden run: a test reads it.
    const char* const log = std::getenv("STARTOPIA_LOG");
    if (log && *log)
        re::log_open(log);
    else if (!hidden)
        re::log_open(exe_folder() + "startopia.log");
    try {
        const Options o = parse(argc, argv);
        // ffmpeg of -showcase-record runs under the same limit and takes more than the game.
        re::limit_memory("STARTOPIA_MEM_MB", o.record.empty() ? 1024 : 4096);
        // The sound output asks for it by itself.
        if (o.background)
#ifdef _WIN32
            _putenv_s("STARTOPIA_BACKGROUND", "1");
#else
            setenv("STARTOPIA_BACKGROUND", "1", 1);
#endif
        return run(o);
    } catch (const CannotOpen& e) {
        return fail(
            std::string(e.what()) + " (choose the folder of StarTopia in the launcher, or start with -data <folder>)",
            hidden);
    } catch (const std::exception& e) {
        return fail(e.what(), hidden);
    }
}

}  // namespace

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return start(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return start(argc, argv);
}
#endif
