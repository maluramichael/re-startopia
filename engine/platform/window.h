// The game window. In background mode (STARTOPIA_BACKGROUND, tests, -shot) it lies outside every monitor and never
// takes the focus.
#pragma once
#include <windows.h>

#include <functional>

namespace startopia {

// What the player does with mouse and keyboard; x and y in client pixels.
struct Input {
    enum class Kind { kMove, kPress, kRelease, kChar, kWheel, kCancel, kEscape };  // kCancel: right button
    Kind kind;
    int x = 0, y = 0;
    char c = 0;     // kChar: in the system's code page, '\b' and '\r' included
    int wheel = 0;  // kWheel: notches, away from the player is positive
};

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
    // Shows the pointer of Windows over the window although there is input, or hides it again.
    void show_pointer(bool on = true) { pointer_ = on; }
    // Handles pending messages without waiting.
    void pump();

private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    HWND hwnd_ = nullptr;
    bool pointer_ = false;
    int wheel_ = 0;  // parts of a notch not yet reported
    std::function<void()> paint_;
    std::function<void(const Input&)> input_;
    std::function<bool()> idle_;
};

}  // namespace startopia
