// The game window. In background mode (STARTOPIA_BACKGROUND, tests, -shot) it lies outside every monitor and never
// takes the focus.
#pragma once
#include <windows.h>

#include <functional>

namespace startopia {

// What the player does with mouse and keyboard; x and y in client pixels.
struct Input {
    enum class Kind { kMove, kPress, kRelease, kChar, kWheel, kTick, kCancel };  // kCancel: right button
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
    // Message loop until the window closes (Esc or the close button); paint runs for every WM_PAINT.
    // With input the mouse pointer of Windows is hidden over the window: the game draws its own.
    void run(std::function<void()> paint, std::function<void(const Input&)> input = nullptr);
    void close();
    // From now on the input gets a kTick about every 15 ms.
    void start_ticks();
    // Shows the pointer of Windows over the window although there is input.
    void show_pointer() { pointer_ = true; }
    // Handles pending messages without waiting.
    void pump();

private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    HWND hwnd_ = nullptr;
    bool pointer_ = false;
    int wheel_ = 0;  // parts of a notch not yet reported
    std::function<void()> paint_;
    std::function<void(const Input&)> input_;
};

}  // namespace startopia
