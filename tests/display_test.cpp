// Any window size: the interface's factor, the hits of the mouse, window modes, startopia.ini, and the pictures at the
// resolutions the game is meant for. Windows are invisible (background), nothing system-wide happens.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <re/test.h>

#include "gfx/layout.h"
#include "gfx/renderer.h"
#include "menu/front_end.h"
#include "options.h"
#include "platform.h"
#include "platform/settings.h"
#include "platform/window.h"
#include "shots.h"
#include "station_play.h"

using namespace startopia;
using re::test::check;

namespace {

struct Size {
    int w, h;
};
constexpr Size kSizes[] = {{1024, 768}, {1920, 1080}, {2560, 1440}, {3840, 2160}};

std::string name_of(const Size& s) {
    return std::to_string(s.w) + "x" + std::to_string(s.h);
}

// The window pixel in the middle of a rectangle of design pixels.
Pointer on_screen(const Layout& l, const Rect& r) {
    return {static_cast<int>(l.x + (r.x + r.w / 2.0f) * l.scale), static_cast<int>(l.y + (r.y + r.h / 2.0f) * l.scale)};
}

Pointer middle(const re::ViewRect& r) {
    return {r.x + r.w / 2, r.y + r.h / 2};
}

// The frame in a window of that size, drawn by Direct3D 9 as the program does, in software where there is none.
Image drawn(Renderer* renderer, const Frame& frame, const Size& size) {
    Image out;
    if (renderer && renderer->draw_frame(frame, &out)) return out;
    check(renderer == nullptr, "drawn at " + name_of(size));
    out = Image(size.w, size.h);
    compose(frame, out);
    return out;
}

void write(const Image& picture, const std::string& name) {
    keep_shot(name, picture, "write " + name);
}

// How much of a rectangle stayed black, 0 to 1.
double black(const Image& picture, int x0, int x1) {
    size_t n = 0;
    for (int y = 0; y < picture.h; ++y)
        for (int x = x0; x < x1; ++x) n += (picture.at(x, y) & 0xF8F8F8u) == 0;
    return static_cast<double>(n) / (static_cast<double>(x1 - x0) * picture.h);
}

void set_background_variable(const std::string& value) {
#ifdef _WIN32
    _putenv_s("STARTOPIA_BACKGROUND", value.c_str());
#else
    setenv("STARTOPIA_BACKGROUND", value.c_str(), 1);
#endif
}

}  // namespace

// Errors of the command line are thrown by parse, so this is decided without it: the error box shows unless hidden.
RE_TEST(display_hidden_run) {
    const char* old = std::getenv("STARTOPIA_BACKGROUND");
    const std::string mode = old ? old : "";
    const auto hidden = [](std::vector<const char*> args) {
        args.insert(args.begin(), "startopia");
        return hidden_run(static_cast<int>(args.size()), args.data());
    };
    set_background_variable("0");
    check(!hidden({"-playintro", "abc"}), "a bad value of a watched run is shown");
    for (const char* hides : {"-background", "-quit", "-shot"})
        check(hidden({"-credits", "abc", hides}), std::string("a bad value stays silent with ") + hides);
    set_background_variable("1");
    check(hidden({"-credits", "abc"}), "a bad value stays silent with the environment variable");
    set_background_variable(mode);
}

// The performance display stays out of every run whose pictures are kept or compared.
RE_TEST(display_performance_runs) {
    const char* old = std::getenv("STARTOPIA_BACKGROUND");
    const std::string mode = old ? old : "";
    set_background_variable("0");
    const auto allowed = [](std::vector<const char*> args) {
        args.insert(args.begin(), "startopia");
        return performance_allowed(parse(static_cast<int>(args.size()), args.data()));
    };
    check(allowed({}) && allowed({"-station", "1"}), "a game that is played");
    const std::vector<std::vector<const char*>> others = {
        {"-background"}, {"-quit"}, {"-shot", "a.bmp"}, {"-autopilot"}, {"-showcase"}, {"-showcase-record", "a.mp4"}};
    for (const auto& args : others) check(!allowed(args), std::string("not with ") + args[0]);
    set_background_variable(mode);
}

// Every backend lays it over what the window shows and leaves it out of the shot.
RE_TEST(display_performance_overlay) {
    constexpr int kW = 640, kH = 480;
    Window window("test", kW, kH, true);
#ifdef _WIN32
    check(keep_what_is_drawn(window.hwnd()), "the window keeps what is drawn");
#endif
    std::vector<std::unique_ptr<Renderer>> renderers;
    renderers.push_back(make_gdi_renderer(window));
    if (kHasDirect3d) {
        std::string why;
        if (auto d3d9 = make_d3d9_renderer(window, &why))
            renderers.push_back(std::move(d3d9));
        else
            check(std::getenv("CI") != nullptr, "Direct3D 9 device (" + why + ")");
    }
    window.pump();
    Image white(1, 1);
    white.px[0] = 0xFFFFFFFFu;
    for (const auto& renderer : renderers) {
        re::perf::Display perf;
        renderer->set_overlay(&perf);
        for (const re::perf::Level level : {re::perf::Level::Off, re::perf::Level::Small, re::perf::Level::Detailed}) {
            const std::string at = std::string(renderer->name()) + " " + re::perf::kLevelNames[static_cast<int>(level)];
            perf.set_level(level);
            Image shot;
            // Long enough for a frame rate and a curve.
            for (int i = 0; i < 40; ++i) {
                check(renderer->draw(white, {0, 0, kW, kH}, &shot), at + ": drawn");
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
            size_t dark = 0;
            for (const uint32_t pixel : shot.px) dark += pixel != 0xFFFFFFFFu;
            check(shot.px.size() == kW * kH && dark == 0, at + ": the shot is clean");
            const re::perf::Image* panel = perf.image(kW, kH);
            check((panel != nullptr) == (level != re::perf::Level::Off), at + ": a picture to show");
            check(!panel || perf.stats().fps > 0, at + ": the frames are counted");
#ifdef _WIN32
            const Image shown = window_picture(window.hwnd());
            write(shown, "performance-" + std::string(renderer->name()) + "-" +
                             re::perf::kLevelNames[static_cast<int>(level)]);
            // The panel is top right, over the white; without one that stays white.
            const uint32_t corner = panel ? shown.at(panel->x, panel->y) : shown.at(kW - 5, 5);
            check(((corner & 0xFFFFFF) != 0xFFFFFF) == (panel != nullptr), at + ": in the window");
#endif
        }
    }
}

RE_TEST(display_interface_factor) {
    struct Case {
        Size size;
        float ui;
    };
    // The table of the playbook for 640x480, and windows taller than 4:3.
    const Case cases[] = {{{640, 480}, 1},     {{800, 600}, 1},        {{1024, 768}, 1.6f}, {{1280, 720}, 1.5f},
                          {{1366, 768}, 1.6f}, {{1600, 900}, 2},       {{1920, 1080}, 2},   {{2560, 1080}, 2},
                          {{2560, 1440}, 3},   {{3440, 1440}, 3},      {{3840, 2160}, 4},   {{320, 240}, 0.5f},
                          {{1280, 1024}, 2},   {{1080, 1920}, 1.6875f}};
    for (const Case& c : cases) {
        const float ui = make_layout(c.size.w, c.size.h, 0, true, false).ui;
        check(std::abs(ui - c.ui) < 0.01f, name_of(c.size) + ": factor " + std::to_string(ui));
    }
    check(make_layout(3840, 2160, 2, true, false).ui == 2, "capped");
    check(std::abs(make_layout(1920, 1080, 0, false, false).ui - 2.25f) < 0.01f, "fractional");
}

RE_TEST(display_hits) {
    const Rect button{217, 130, 219, 29};  // Play Missions of the main menu
    for (const Size& size : {kSizes[0], kSizes[1], kSizes[2], kSizes[3], Size{1280, 1024}, Size{3440, 1440}}) {
        const std::string at = name_of(size);
        // Menu: the buttons lie on the ship, both centred and scaled alike.
        const Layout menu = make_layout(size.w, size.h, 0, true, true);
        Pointer p = on_screen(menu, button);
        check(button.contains(menu.scene_x(p.x), menu.scene_y(p.y)), at + ": menu button");
        check(std::abs(menu.scene_x(size.w / 2) - 320) <= 1, at + ": centred");

        // Station: the 3D view fills the height and shows more to the sides, the slots keep to the lower right corner.
        const Layout l = make_layout(size.w, size.h, 0, true, false);
        check(std::abs(l.scene_x(size.w / 2) - 320) <= 1 && std::abs(l.scene_y(size.h / 2) - 240) <= 1,
              at + ": the camera looks at the middle");
        check(l.scene_x(0) <= 0 && l.scene_y(0) <= 0, at + ": nothing of the 640x480 is cut off");
        if (size.w * 3 > size.h * 4) check(l.scene_x(0) < -50 && l.scene_y(0) == 0, at + ": more to the sides");
        for (int i = 0; i < 10; ++i) {
            const Rect slot = Hand::slot(i, l.ui_width, l.ui_height);
            const re::ViewRect where = l.place(slot);
            p = middle(where);
            check(slot.contains(l.ui_x(p.x), l.ui_y(p.y)), at + ": slot");
            check(where.x >= 0 && where.x + where.w <= size.w && where.y + where.h <= size.h, at + ": slot visible");
            check(size.w - (where.x + where.w) <= 5 * l.ui, at + ": slot at the right edge");
        }
    }
}

// At fractional factors every window pixel of a drawn button, and none beside it, hits it.
RE_TEST(display_hit_edges) {
    for (const Size& size : {Size{1028, 749}, Size{1024, 768}, Size{1280, 720}, Size{1921, 1003}}) {
        for (const bool menu : {false, true}) {
            const Layout l = make_layout(size.w, size.h, 0, true, menu);
            const Rect r{menu ? 217 : 135, menu ? 130 : 301, 60, 29};
            // Where compose draws it: the menu's widgets within the 640x480 picture, a panel on its own.
            Image white(1, 1), target(size.w, size.h), picture(kScreenWidth, kScreenHeight);
            white.px[0] = 0xFFFFFFFFu;
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x) picture.at(x, y) = 0xFFFFFFFFu;
            Frame frame;
            frame.layers = {menu ? Layer{&picture, l.design()} : Layer{&white, l.place(r)}};
            compose(frame, target);
            size_t wrong = 0;
            for (int y = 0; y < size.h; ++y)
                for (int x = 0; x < size.w; ++x) {
                    const bool hit = menu ? r.contains(l.scene_x(x), l.scene_y(y)) : r.contains(l.ui_x(x), l.ui_y(y));
                    wrong += hit != (target.at(x, y) == 0xFFFFFFFFu);
                }
            check(wrong == 0, name_of(size) + (menu ? " menu: " : " panel: ") + std::to_string(wrong) +
                                  " pixels hit beside the button");
        }
    }
}

RE_TEST_DATA(display_menu_click) {
    FrontEnd front(game_dir + "/app", "English", "");
    const Layout l = make_layout(1920, 1080, 0, true, true);
    // "New" of the profile screen, where it is on a Full HD window.
    const Pointer p = on_screen(l, {209, 129, 106, 29});
    front.press(l.scene_x(p.x), l.scene_y(p.y));
    front.release(l.scene_x(p.x), l.scene_y(p.y));
    check(front.screen() == Screen::kNewProfile, "clicked");

    // Options of the main menu: window, size, interface, and back.
    front.type('a');
    front.type('\r');
    front.click(368, 382);
    check(front.screen() == Screen::kMain, "main menu");
    front.set_display({0, 0, 0, 0, {{800, 600}, {1920, 1080}}});
    front.click(320, 284);
    check(front.screen() == Screen::kDisplay && !front.take_display_change(), "options");
    Image shot;
    front.draw(shot);
    write(shot, "options");
    front.click(320, 144);
    check(front.take_display_change() && front.display().window == 1, "borderless");
    front.click(320, 179);
    check(front.display().width == 800 && front.display().height == 600, "first mode");
    front.click(320, 179);
    front.click(320, 179);
    check(front.display().width == 0 && front.take_display_change(), "back to automatic");
    front.click(320, 214);
    check(front.display().ui_scale == 1, "interface 1x");
    front.click(284, 382);
    check(front.screen() == Screen::kMain, "back");
}

RE_TEST(display_settings_file) {
    const std::string path = temp_folder() + "startopia_settings.ini";
    std::ofstream(path) << "# mine\nwindow=borderless\nmusic=3\nwidth=abc\n height = 1440 \n";
    Settings s = load_settings(path);
    check(s.window == WindowMode::kBorderless && s.width == 0 && s.height == 1440 && s.integer_scale, "read");
    s.window = WindowMode::kFullscreen, s.width = 2560, s.blur_borders = false;
    check(s.performance_display == re::perf::Level::Off && s.performance_corner == re::perf::Corner::TopRight,
          "the performance display is off by default");
    check(!set(s, "performance_display", "big") && !set(s, "performance_corner", "top"), "bad words");
    check(set(s, "performance_display", "detailed") && set(s, "performance_corner", "bottom_left"), "set");
    check(save_settings(path, s), "written");
    const Settings back = load_settings(path);
    check(back.window == WindowMode::kFullscreen && back.width == 2560 && !back.blur_borders, "read again");
    check(back.performance_display == re::perf::Level::Detailed &&
              back.performance_corner == re::perf::Corner::BottomLeft,
          "the performance display is read again");
    std::ifstream in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    check(text.find("# mine\n") != std::string::npos && text.find("music=3\n") != std::string::npos,
          "other lines kept");
    int w = 0, h = 0;
    check(parse_size("3840x2160", w, h) && w == 3840 && h == 2160 && !parse_size("x", w, h) && !parse_size("5", w, h),
          "sizes");
}

#ifdef _WIN32
RE_TEST(display_settings_volumes) {
    const std::string path = temp_folder() + process_id() + "_volumes.ini";
    std::ofstream(path) << "master_volume=50\nmusic_volume=0\nsfx_volume=101\nvoice_volume=loud\n";
    Settings s = load_settings(path);
    check(s.master_volume == 50 && s.music_volume == 0, "read");
    check(s.sfx_volume == 100 && s.voice_volume == 100, "refused values leave the default");
    check(!set(s, "voice_volume", "-1") && !set(s, "voice_volume", ""), "and are refused");
    const Levels now = levels(s);
    check(now.music == 0 && now.sfx == 0.5f && now.voice == 0.5f, "master counts for each kind");
    s.voice_volume = 35;
    check(save_settings(path, s) && load_settings(path).voice_volume == 35, "written and read back");
    std::remove(path.c_str());
}

RE_TEST(display_window_modes) {
    Window window("test", 640, 480, true);
    const auto client = [&] { return window.client_size(); };
    MONITORINFO monitor = {sizeof(monitor)};
    GetMonitorInfoA(MonitorFromWindow(window.hwnd(), MONITOR_DEFAULTTOPRIMARY), &monitor);
    const Size screen{monitor.rcMonitor.right - monitor.rcMonitor.left,
                      monitor.rcMonitor.bottom - monitor.rcMonitor.top};

    window.set_mode(WindowMode::kWindowed, 3840, 2160);
    check(client().w == 3840 && client().h == 2160, "larger than the monitor");
    window.set_mode(WindowMode::kWindowed, 800, 600);
    int changes = 0;
    window.set_toggle(WindowMode::kBorderless, 0, 0, [&] { ++changes; });
    const auto alt_enter = [&](bool repeated) {
        SendMessageA(window.hwnd(), WM_SYSKEYDOWN, VK_RETURN, (1L << 29) | (repeated ? 1L << 30 : 0));
    };
    alt_enter(false);
    check(window.mode() == WindowMode::kBorderless && changes == 1, "Alt+Enter");
    check((GetWindowLongA(window.hwnd(), GWL_STYLE) & (WS_POPUP | WS_CAPTION)) == WS_POPUP, "no frame");
    check(client().w == screen.w && client().h == screen.h, "the monitor's size");
    check(MonitorFromWindow(window.hwnd(), MONITOR_DEFAULTTONULL) == nullptr, "a test stays off the screen");
    alt_enter(true);
    check(window.mode() == WindowMode::kBorderless && changes == 1, "held");
    check(SendMessageA(window.hwnd(), WM_SYSCHAR, VK_RETURN, 1L << 29) == 0, "no beep");
    alt_enter(false);
    check(window.mode() == WindowMode::kWindowed && client().w == 800 && client().h == 600, "back to the old size");
    check((GetWindowLongA(window.hwnd(), GWL_STYLE) & WS_CAPTION) == WS_CAPTION, "framed again");
    window.set_toggle(WindowMode::kFullscreen, 0, 0);
    alt_enter(false);
    check(window.mode() == WindowMode::kFullscreen && client().w == screen.w, "full screen");
}
#endif

RE_TEST(display_mouse_capture) {
    for (int bits = 0; bits < 32; ++bits) {
        const bool wanted = bits & 1, armed = bits & 2, front = bits & 4, minimized = bits & 8, background = bits & 16;
        check(mouse_capture_wanted(wanted, armed, front, minimized, background) == (bits == 7), "mouse capture");
    }
}

#ifdef _WIN32
// The card draws a frame with layers as the software does, at a size beside 640x480.
RE_TEST(display_d3d9_layers) {
    Window window("test", 1280, 720, true);
    std::string why;
    const auto d3d9 = make_d3d9_renderer(window, &why);
    if (!d3d9) {
        check(std::getenv("CI") != nullptr, "Direct3D 9 device (" + why + ")");
        return;
    }
    window.pump();
    Image picture(20, 10), clear(2, 2);
    for (int y = 0; y < picture.h; ++y)
        for (int x = 0; x < picture.w; ++x)
            picture.at(x, y) = x < 10 ? 0xFF000000u | static_cast<uint32_t>(x * 25 << 16 | y * 25 << 8) : 0;
    clear.at(0, 0) = clear.at(1, 1) = 0x80000000u;  // half dark
    Frame frame;
    frame.layers = {{&picture, {100, 50, 60, 30}}, {&clear, {100, 50, 1000, 600}}};
    Image soft(1280, 720), card;
    compose(frame, soft);
    check(d3d9->draw_frame(frame, &card) && card.w == soft.w && card.h == soft.h, "drawn");
    HDC dc = GetDC(nullptr);
    const bool wide = GetDeviceCaps(dc, BITSPIXEL) != 16;
    ReleaseDC(nullptr, dc);
    size_t off = 0;
    for (size_t i = 0; wide && i < card.px.size() && i < soft.px.size(); ++i)
        off += (card.px[i] & 0xFFFFFF) != (soft.px[i] & 0xFFFFFF);
    check(off == 0, std::to_string(off) + " pixels differ from the software picture");
}
#endif

// Main menu, mission 1 with its panel, and the pause menu at every size. STARTOPIA_SHOTS=<folder> writes them all, else
// only Full HD is drawn and checked.
RE_TEST_DATA(display_resolutions) {
    const std::string dir = game_dir + "/app";
    FrontEnd front(dir, "English", "");
    front.click(262, 144);
    front.type('a');
    front.type('\r');
    front.click(368, 382);
    check(front.screen() == Screen::kMain, "main menu");

    StationPlay station(dir, 1);
    // The crates of the opening block, which the script would set down after its first words.
    for (const PortablePlacement& crate : load_mission(dir, 1).portables) station.world.add_portable(crate);
    while (!station.world.portables.empty() && station.world.beam_in(0)) {
    }
    check(station.world.buffer.size() == 3, "three crates in the buffer");

    for (const Size& size : kSizes) {
        if (size.h != 1080 && !shots_folder()) continue;
        const std::string at = name_of(size);
        Window window("test", size.w, size.h, true);
        std::string why;
        const auto d3d9 = make_d3d9_renderer(window, &why);
        window.pump();
        const int side = (size.w - size.h * 4 / 3) / 2;  // beside the middle 4:3

        const Layout menu = make_layout(size.w, size.h, 0, true, true);
        front.move(menu.scene_x(size.w / 3), menu.scene_y(size.h * 3 / 4));
        const Image main_menu = drawn(d3d9.get(), front.frame(menu), size);
        write(main_menu, "menu-" + at);
        if (side > 0) check(black(main_menu, 0, side) < 0.2, at + ": the nebula fills the sides");

        const Layout l = make_layout(size.w, size.h, 0, true, false);
        station.set_layout(l);
        station.run(window);  // the crates beamed away are gone from the floor
        // The crate of the port's plan: a click on its slot selects it, which brings the buttons up.
        int plan = 0;
        for (size_t i = 0; i < station.world.buffer.size(); ++i)
            if (station.world.buffer[i].type == "hard_plan_crate") plan = static_cast<int>(i);
        station.cancel();
        const Pointer slot = middle(l.place(Hand::slot(plan, l.ui_width, l.ui_height)));
        station.point(slot.x, slot.y);
        station.press();
        check(station.hand.selected() == plan, at + ": the slot under the mouse");
        const Pointer unpack = middle(l.place(Hand::button(Hand::kUnpack, l.ui_width, l.ui_height)));
        station.point(unpack.x, unpack.y);
        station.press();
        check(station.hand.unpacking(), at + ": Unpack under the mouse");
        station.point(size.w * 3 / 5, size.h * 3 / 5);
        const Image game = drawn(d3d9.get(), station.view(1, true), size);
        write(game, "station-" + at);
        if (side > 0)
            check(black(game, 0, side) < 0.5 && black(game, size.w - side, size.w) < 0.5,
                  at + ": the station fills the sides");

        station.escape();
        front.pause(false, false);
        front.move(menu.scene_x(size.w / 2), menu.scene_y(size.h / 2));
        write(drawn(d3d9.get(), front.frame(menu), size), "pause-" + at);
        front.return_to_main();
        station.escape();
        station.cancel();
    }
}
