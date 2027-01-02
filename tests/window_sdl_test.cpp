// The window on macOS: what SDL reports reaches the game as Input. SDL's dummy driver has no screen, so nothing shows.
// Typed text is not pushed: sdl2-compat 2.32 crashes on a pushed SDL_TEXTINPUT.
#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <re/test.h>

#include "core/clock.h"
#include "films.h"
#include "gfx/renderer.h"
#include "platform.h"
#include "platform/files.h"
#include "platform/window.h"

using namespace startopia;
using re::test::check;

namespace {

SDL_Event key(SDL_Keycode code, int modifiers = KMOD_NONE) {
    SDL_Event e = {};
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = code;
    e.key.keysym.mod = static_cast<Uint16>(modifiers);
    return e;
}

SDL_Event button(Uint32 type, Uint8 which, int x, int y) {
    SDL_Event e = {};
    e.type = type;
    e.button.button = which;
    e.button.x = x, e.button.y = y;
    return e;
}

SDL_Event wheel(int notches) {
    SDL_Event e = {};
    e.type = SDL_MOUSEWHEEL;
    e.wheel.y = notches;
    return e;
}

// While it lives, SDL has no screen: a window outside background mode would show on the desktop.
struct DummyScreen {
    explicit DummyScreen(const char* driver = "dummy") { SDL_setenv("SDL_VIDEODRIVER", driver, 1); }
    ~DummyScreen() { SDL_setenv("SDL_VIDEODRIVER", "", 1); }
    DummyScreen(const DummyScreen&) = delete;
    DummyScreen& operator=(const DummyScreen&) = delete;
};

}  // namespace

RE_TEST(sdl_background_has_no_window) {
    Window window("test", 3840, 2160, true);
    check(!SDL_WasInit(SDL_INIT_VIDEO), "SDL's video is not even started");
    check(window.client_size().w == 3840 && window.client_size().h == 2160, "any size");
    check(!window.in_front() && !window.held(HeldKey::kUp), "never in front");
    window.set_mode(WindowMode::kBorderless, 0, 0);
    check(window.mode() == WindowMode::kBorderless && window.client_size().w != 3840, "borderless is recorded");
    window.set_mode(WindowMode::kWindowed, 0, 0);
    check(window.client_size().w == 3840 && window.client_size().h == 2160, "back to the old size");
    const auto renderer = make_gdi_renderer(window);
    Image shot;
    check(renderer->draw(Image(4, 4), {0, 0, 4, 4}, &shot) && shot.w == 3840, "drawn all the same");
}

#ifndef __APPLE__
RE_TEST(linux_user_folder_is_below_xdg_data_home) {
    const char* before = SDL_getenv("XDG_DATA_HOME");
    const std::string old = before ? before : "", home = temp_folder() + "xdg/share";
    SDL_setenv("XDG_DATA_HOME", home.c_str(), 1);
    const std::string folder = user_folder();
    SDL_setenv("XDG_DATA_HOME", old.c_str(), 1);
    check(folder == home + "/re-startopia/" && path_exists(folder), "the player's folder: " + folder);
}
#endif

RE_TEST(sdl_typed_letters) {
    check(letters_of("a\xC3\xA4") == std::vector<char>{'a', '\xE4'}, "one byte each");
    check(letters_of("\xE2\x82\xAC").empty() && letters_of("\xC3").empty(), "others are dropped");
}

RE_TEST(sdl_window_input) {
    const DummyScreen screen;
    {
        Window window("test", 640, 480, false);
        check(window.client_size().w == 640 && window.client_size().h == 480, "the size asked for");
        std::vector<Input> got;
        int paints = 0, changes = 0;
        window.set_toggle(WindowMode::kBorderless, 0, 0, [&] { ++changes; });
        SDL_Event events[] = {button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, 12, 34),
                              button(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, 13, 35),
                              button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_RIGHT, 1, 1),
                              wheel(-2),
                              key(SDLK_BACKSPACE),
                              key(SDLK_RETURN),
                              key(SDLK_RETURN, KMOD_LALT),
                              key(SDLK_ESCAPE)};
        int rounds = 0;
        window.run([&] { ++paints; },
                   [&](const Input& input) {
                       // The key events beside them are the F10 menu's (internal_menu_test.cpp).
                       if (input.kind != Input::Kind::kMove && input.kind < Input::Kind::kKey) got.push_back(input);
                       if (input.kind == Input::Kind::kEscape) window.close();
                   },
                   [&] {
                       if (++rounds == 1)
                           for (SDL_Event& e : events) SDL_PushEvent(&e);
                       if (rounds > 100) window.close();
                       return true;
                   });
        using K = Input::Kind;
        const std::vector<K> kinds = {K::kPress, K::kRelease, K::kCancel, K::kWheel, K::kChar, K::kChar, K::kEscape};
        check(got.size() == kinds.size(), std::to_string(got.size()) + " inputs");
        for (size_t i = 0; i < got.size() && i < kinds.size(); ++i)
            check(got[i].kind == kinds[i], "input " + std::to_string(i));
        if (got.size() == kinds.size()) {
            check(got[0].x == 12 && got[0].y == 34 && got[1].x == 13, "where the button went down and up");
            check(got[3].wheel == -2, "notches");
            check(got[4].c == '\b' && got[5].c == '\r', "Backspace and Enter");
        }
        check(paints > 0, "painted");
        check(changes == 1 && window.mode() == WindowMode::kBorderless, "Alt+Enter");
    }
}

// Where the screen has no OpenGL, or the renderer on it did not start, the same window shows pictures.
RE_TEST(sdl_window_shows_pictures_without_opengl) {
#ifdef __APPLE__
    const DummyScreen screen;
#else
    const DummyScreen screen("offscreen");  // has OpenGL where the driver is there
#endif
    Window window("test", 640, 480, false);
    window.set_mode(WindowMode::kBorderless, 0, 0);
    const WindowSize size = window.client_size();
    std::printf("OpenGL in the window: %s\n", window.open_gl(nullptr) ? "yes" : "no");
    Image shot;
    check(make_gdi_renderer(window)->draw(Image(4, 4), {0, 0, 4, 4}, &shot), "a picture is shown");
    std::string why;
    check(!window.open_gl(&why) && !why.empty(), "no OpenGL from then on: " + why);
    check(window.client_size().w == size.w && window.client_size().h == size.h, "as large as before");
    const Window pictures("test", 640, 480, false, nullptr, Shown::kPictures);
    check(pictures.client_size().w == 640, "opened for pictures");
}

RE_TEST(sdl_window_throws_on) {
    Window window("test", 640, 480, true);
    std::string thrown;
    try {
        window.run([] { throw std::runtime_error("broken take"); });
    } catch (const std::runtime_error& e) {
        thrown = e.what();
    }
    check(thrown == "broken take", "out of run()");
}

// A click leaves the first film, Enter the second; other keys do not.
RE_TEST_DATA(sdl_films_are_left_by_the_player) {
    const DummyScreen screen;
    Window window("test", 640, 480, false);
    const auto renderer = make_gdi_renderer(window);
    check(std::string(SDL_GetCurrentVideoDriver()) == "dummy", "nothing shows");
    window.pump();
    std::vector<std::string> files;
    for (const std::string& film : intro_films()) files.push_back(game_dir + "/app/Intro/" + film);
    files.insert(files.begin() + 1, game_dir + "/app/Intro/missing.bik");
    std::thread player([] {
        const auto send = [](SDL_Event e) {
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            SDL_PushEvent(&e);
        };
        send(key(SDLK_F1));
        send(button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, 5, 5));
        send(button(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, 5, 5));
        std::this_thread::sleep_for(std::chrono::seconds(3));  // the second film is read
        send(key(SDLK_RETURN));
    });
    const double start = clock_seconds();
    const bool heard = play_films(files, 0, window, *renderer);
    const double seconds = clock_seconds() - start;
    player.join();
    check(heard, "sound of both");
    check(seconds > 1.4 && seconds < 15, "left after the inputs, not at the end: " + std::to_string(seconds) + " s");
    check(window.is_open(), "the window stays");
}
