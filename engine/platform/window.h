// The game window: windowed, borderless or full screen, switched with Alt+Enter. In background mode
// (STARTOPIA_BACKGROUND, tests, -shot) it lies outside every monitor, never takes the focus, never changes the display
// and never holds the mouse. window.cpp is Windows; window_sdl.cpp is macOS, where background mode has no window at
// all.
#pragma once
#ifdef _WIN32
#include <windows.h>
#endif

#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "gfx/image.h"
#include "platform/settings.h"

#ifndef _WIN32
namespace re::sdl {
class Window;
}
#endif

namespace startopia {

// The keys kKey and kKeyUp carry, by the codes of Windows on every system.
namespace keys {
constexpr int kReturn = 0x0D, kEscape = 0x1B, kPageUp = 0x21, kPageDown = 0x22;
constexpr int kLeft = 0x25, kUp = 0x26, kRight = 0x27, kDown = 0x28;
constexpr int kF1 = 0x70, kF10 = 0x79, kF12 = 0x7B;
}  // namespace keys

// What the player does with mouse and keyboard; x and y in client pixels.
struct Input {
    // kCancel: right button. kKey and kKeyUp: a key went down or up, beside what the other kinds say about it.
    enum class Kind { kMove, kPress, kRelease, kChar, kWheel, kCancel, kEscape, kKey, kKeyUp };
    Kind kind;
    int x = 0, y = 0;
    char c = 0;           // kChar: in the system's code page, '\b' and '\r' included
    int wheel = 0;        // kWheel: notches, away from the player is positive
    int key = 0;          // kKey, kKeyUp, kEscape and the Enter of kChar: the code of the key (keys)
    bool repeat = false;  // the key has been held down and comes again
    bool ctrl = false;    // kKey: a Ctrl key is held with it
};

// Pixels of a client area or a display.
struct WindowSize {
    int w = 0, h = 0;
};

// What is asked for while it is held down. kLook: right Ctrl or the middle button. kCancel: the right button.
enum class HeldKey { kUp, kDown, kLeft, kRight, kInsert, kDelete, kLook, kCancel };

struct Pointer {
    int x = 0, y = 0;
};

// Where a window goes that must not take the focus (-showcase): outer size in screen pixels; w 0: where Windows puts
// it.
struct Tile {
    int x = 0, y = 0, w = 0, h = 0;
};

// What a window is opened for. SDL needs to know it before: one with OpenGL (kCard) cannot show pictures, and the other
// way round. On Windows every window does both.
enum class Shown { kCard, kPictures };

// The pointer is held in the window only while all of this is so.
inline bool mouse_capture_wanted(bool wanted, bool armed, bool foreground, bool minimized, bool background) {
    return wanted && armed && foreground && !minimized && !background;
}

// Own pixels instead of the blurry upscaling of Windows at 125 % and more. Call before asking for sizes.
void set_dpi_aware();

// The largest whole multiple of 640x480 whose window fits on the desktop. On macOS a background run does not ask the
// system: it gets 1280x960 and no display modes.
WindowSize start_window_size(bool background);

// Width and height of the display's modes of at least 640x480, smallest first.
std::vector<std::pair<int, int>> display_sizes(bool background);

#ifndef _WIN32
// Typed text as the game takes it: the letters of the Western code page, which equal Unicode there. Others are dropped.
std::vector<char> letters_of(const char* utf8);
#endif

class Window {
public:
    // quiet: shown there without taking the focus.
    Window(const char* title, int client_width, int client_height, bool background, const Tile* quiet = nullptr,
           Shown shown = Shown::kCard);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

#ifdef _WIN32
    HWND hwnd() const { return hwnd_; }
#else
    // The window with its OpenGL context, in background mode a hidden one that the first call opens. nullptr and the
    // reason in why: it has none.
    re::sdl::Window* open_gl(std::string* why);
#endif
    // The client area; 0 x 0 while minimised.
    WindowSize client_size() const;
    // Shows a picture of the client area's size. A window of SDL that has OpenGL is opened anew without it.
    void show(const Image& picture);
    // paint runs again: soon, or before this returns.
    void redraw();
    void redraw_now();

    // Keys and pointer count only while the window is in front. The pointer is in client pixels and may lie outside.
    bool in_front() const;
    bool held(HeldKey key) const;
    Pointer pointer() const;
    void set_pointer(Pointer to);

    // Message loop until the window closes (the close button; Esc too without input, else it comes as kEscape); paint
    // runs for every WM_PAINT.
    // With input the mouse pointer of Windows is hidden over the window: the game draws its own.
    // idle runs whenever no message waits and says whether it did something; if not, the loop sleeps until a message
    // comes. A game that draws as fast as the screen takes it does so in idle.
    // What a callback throws comes out of run(), and of pump() and redraw_now() when they ran it.
    void run(std::function<void()> paint, std::function<void(const Input&)> input = nullptr,
             std::function<bool()> idle = nullptr);
    void close();
    bool is_open() const;
    // Handles pending messages without waiting, the player's inputs with input.
    void pump(std::function<void(const Input&)> input = nullptr);

    // width and height: the client area of a window, the display mode of full screen; 0 keeps the window's last size
    // or the desktop's mode. A display mode that is refused leaves borderless.
    void set_mode(WindowMode mode, int width, int height);
    WindowMode mode() const { return mode_; }
    // Alt+Enter goes from windowed to this (borderless or full screen, width and height its display mode, 0: the
    // desktop's) and back. changed runs after it.
    void set_toggle(WindowMode full, int width, int height, std::function<void()> changed = nullptr) {
        full_ = full;
        full_width_ = width, full_height_ = height;
        changed_ = std::move(changed);
    }

    // Holds the pointer inside the window while wanted, in a window only after a click into it. Call every picture:
    // other programs let go of it.
    void confine(bool wanted);

private:
#ifdef _WIN32
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    void mouse(UINT msg, LPARAM lp);
    void key_down(WPARAM wp, LPARAM lp);
    bool system_key_down(WPARAM wp, LPARAM lp);
    void activate_app(bool active);
    void release_mouse();
    void restore_display();
    void rethrow();

    HWND hwnd_ = nullptr;
    RECT windowed_ = {};  // the window's place while it is not windowed
    bool background_ = false, display_changed_ = false, armed_ = false, confined_ = false;
    int wheel_ = 0;             // parts of a notch not yet reported
    std::exception_ptr error_;  // thrown inside the window procedure, not yet thrown on
#else
    struct Sdl;
    void handle_events();
    std::unique_ptr<Sdl> sdl_;                 // none in background mode
    std::unique_ptr<re::sdl::Window> hidden_;  // background mode: for its OpenGL context, never seen
    bool open_ = true, dirty_ = true;
    WindowSize before_;  // the window while it is not windowed, in background mode
#endif
    WindowMode mode_ = WindowMode::kWindowed, full_ = WindowMode::kBorderless;
    int width_ = 0, height_ = 0, full_width_ = 0, full_height_ = 0;  // the last size asked for, the toggle's
    std::function<void()> paint_, changed_;
    std::function<void(const Input&)> input_;
    std::function<bool()> idle_;
};

}  // namespace startopia
