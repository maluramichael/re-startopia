// The game window: windowed, borderless or full screen, switched with Alt+Enter. In background mode
// (STARTOPIA_BACKGROUND, tests, -shot) it lies outside every monitor, never takes the focus, never changes the display
// and never holds the mouse.
#pragma once
#include <windows.h>

#include <functional>
#include <utility>
#include <vector>

#include "platform/settings.h"

namespace startopia {

// What the player does with mouse and keyboard; x and y in client pixels.
struct Input {
    enum class Kind { kMove, kPress, kRelease, kChar, kWheel, kCancel, kEscape };  // kCancel: right button
    Kind kind;
    int x = 0, y = 0;
    char c = 0;     // kChar: in the system's code page, '\b' and '\r' included
    int wheel = 0;  // kWheel: notches, away from the player is positive
};

// The pointer is held in the window only while all of this is so.
inline bool mouse_capture_wanted(bool wanted, bool armed, bool foreground, bool minimized, bool background) {
    return wanted && armed && foreground && !minimized && !background;
}

// Own pixels instead of the blurry upscaling of Windows at 125 % and more. Call before asking for sizes.
void set_dpi_aware();

// The largest whole multiple of 640x480 whose window fits on the desktop.
SIZE start_window_size();

// Width and height of the display's modes of at least 640x480, smallest first.
std::vector<std::pair<int, int>> display_sizes();

class Window {
public:
    Window(const char* title, int client_width, int client_height, bool background);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND hwnd() const { return hwnd_; }
    // Message loop until the window closes (the close button; Esc too without input, else it comes as kEscape); paint
    // runs for every WM_PAINT.
    // With input the mouse pointer of Windows is hidden over the window: the game draws its own.
    // idle runs whenever no message waits and says whether it did something; if not, the loop sleeps until a message
    // comes. A game that draws as fast as the screen takes it does so in idle.
    void run(std::function<void()> paint, std::function<void(const Input&)> input = nullptr,
             std::function<bool()> idle = nullptr);
    void close();
    // Handles pending messages without waiting.
    void pump();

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
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    void release_mouse();
    void restore_display();

    HWND hwnd_ = nullptr;
    bool background_ = false;
    WindowMode mode_ = WindowMode::kWindowed, full_ = WindowMode::kBorderless;
    RECT windowed_ = {};                                             // the window's place while it is not windowed
    int width_ = 0, height_ = 0, full_width_ = 0, full_height_ = 0;  // the last size asked for, the toggle's
    bool display_changed_ = false, armed_ = false, confined_ = false;
    int wheel_ = 0;  // parts of a notch not yet reported
    std::function<void()> paint_, changed_;
    std::function<void(const Input&)> input_;
    std::function<bool()> idle_;
};

}  // namespace startopia
