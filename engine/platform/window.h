// The game window. In background mode (STARTOPIA_BACKGROUND, tests, -shot) it lies outside every monitor and never
// takes the focus.
#pragma once
#include <windows.h>

#include <functional>

namespace startopia {

class Window {
public:
    Window(const char* title, int client_width, int client_height, bool background);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND hwnd() const { return hwnd_; }
    // Message loop until the window closes (Esc or the close button); paint runs for every WM_PAINT.
    void run(std::function<void()> paint);
    // Handles pending messages without waiting.
    void pump();

private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    HWND hwnd_ = nullptr;
    std::function<void()> paint_;
};

}  // namespace startopia
