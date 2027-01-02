#include "platform/window.h"

#include <algorithm>
#include <stdexcept>

#include <re/background.h>

#include "gfx/layout.h"

namespace startopia {
namespace {

const char kClassName[] = "StartopiaEngineWindow";
constexpr DWORD kWindowedStyle = WS_OVERLAPPEDWINDOW, kFullStyle = WS_POPUP;
constexpr UINT kEnterFullscreen = WM_APP + 1;  // full screen again after Alt+Tab, outside the activation

MONITORINFOEXA monitor_of(HWND hwnd) {
    MONITORINFOEXA info = {};
    info.cbSize = sizeof(info);
    GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &info);
    return info;
}

// The window's rectangle around a client area of this size.
SIZE framed(int width, int height) {
    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, kWindowedStyle, FALSE);
    return {rc.right - rc.left, rc.bottom - rc.top};
}

}  // namespace

// Exists since Vista, so looked up.
void set_dpi_aware() {
    using Fn = BOOL(WINAPI*)();
    if (auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware"))) fn();
}

WindowSize start_window_size(bool) {
    set_dpi_aware();
    RECT work = {};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    int scale = 1;
    for (int k = 2; k <= 16; ++k) {
        const SIZE s = framed(kScreenWidth * k, kScreenHeight * k);
        if (s.cx <= work.right - work.left && s.cy <= work.bottom - work.top) scale = k;
    }
    return {kScreenWidth * scale, kScreenHeight * scale};
}

std::vector<std::pair<int, int>> display_sizes(bool) {
    std::vector<std::pair<int, int>> out;
    DEVMODEA mode = {};
    mode.dmSize = sizeof(mode);
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i)
        if (mode.dmPelsWidth >= kScreenWidth && mode.dmPelsHeight >= kScreenHeight)
            out.emplace_back(static_cast<int>(mode.dmPelsWidth), static_cast<int>(mode.dmPelsHeight));
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

Window::Window(const char* title, int client_width, int client_height, bool background, const Tile* quiet, Shown)
    : background_(background), width_(client_width), height_(client_height) {
    set_dpi_aware();
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSA wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1));  // app/startopia.rc
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    RegisterClassA(&wc);  // fails for a second window, which is fine

    const SIZE size = framed(client_width, client_height);
    const int pos = background ? re::kBackgroundPos : CW_USEDEFAULT;
    hwnd_ = CreateWindowExA(background ? WS_EX_NOACTIVATE : 0, kClassName, title, kWindowedStyle, pos, pos, size.cx,
                            size.cy, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("cannot create the window");
    if (background)
        SetWindowPos(hwnd_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else if (quiet)
        SetWindowPos(hwnd_, HWND_TOP, quiet->x, quiet->y, quiet->w, quiet->h,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW | (quiet->w > 0 ? 0 : SWP_NOMOVE | SWP_NOSIZE));
    else
        ShowWindow(hwnd_, SW_SHOW);
}

Window::~Window() {
    release_mouse();
    restore_display();
    if (hwnd_) DestroyWindow(hwnd_);
}

WindowSize Window::client_size() const {
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    return {rc.right, rc.bottom};
}

void Window::show(const Image& picture) {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = picture.w;
    info.bmiHeader.biHeight = -picture.h;  // top down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = GetDC(hwnd_);
    SetDIBitsToDevice(dc, 0, 0, picture.w, picture.h, 0, 0, 0, picture.h, picture.px.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(hwnd_, dc);
}

void Window::redraw() {
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Window::redraw_now() {
    redraw();
    UpdateWindow(hwnd_);
    rethrow();
}

void Window::rethrow() {
    if (error_) std::rethrow_exception(std::exchange(error_, nullptr));
}

bool Window::in_front() const {
    return GetForegroundWindow() == hwnd_;
}

bool Window::held(HeldKey key) const {
    const auto down = [](int code) { return GetKeyState(code) < 0; };
    switch (key) {
        case HeldKey::kUp:
            return down(VK_UP);
        case HeldKey::kDown:
            return down(VK_DOWN);
        case HeldKey::kLeft:
            return down(VK_LEFT);
        case HeldKey::kRight:
            return down(VK_RIGHT);
        case HeldKey::kInsert:
            return down(VK_INSERT);
        case HeldKey::kDelete:
            return down(VK_DELETE);
        case HeldKey::kLook:
            return down(VK_RCONTROL) || down(VK_MBUTTON);
        case HeldKey::kCancel:
            return down(VK_RBUTTON);  // the physical one that is pressed as the right one, swapped buttons included
    }
    return false;
}

Pointer Window::pointer() const {
    POINT p = {};
    GetCursorPos(&p);
    ScreenToClient(hwnd_, &p);
    return {p.x, p.y};
}

void Window::set_pointer(Pointer to) {
    POINT p = {to.x, to.y};
    ClientToScreen(hwnd_, &p);
    SetCursorPos(p.x, p.y);
}

void Window::close() {
    if (hwnd_) DestroyWindow(hwnd_);
}

// Puts the desktop's display mode back after a full screen.
void Window::restore_display() {
    if (!display_changed_) return;
    display_changed_ = false;
    ChangeDisplaySettingsA(nullptr, 0);
}

void Window::set_mode(WindowMode mode, int width, int height) {
    if (!hwnd_) return;
    if (mode_ == WindowMode::kWindowed && !IsIconic(hwnd_)) GetWindowRect(hwnd_, &windowed_);
    const WindowMode before = mode_;
    mode_ = mode;
    width_ = width, height_ = height;
    release_mouse();
    armed_ = mode != WindowMode::kWindowed;
    restore_display();
    const UINT flags = SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW;
    if (mode == WindowMode::kWindowed) {
        SetWindowLongPtrA(hwnd_, GWL_STYLE, kWindowedStyle | WS_VISIBLE);
        const SIZE size = width > 0 && height > 0
                              ? framed(width, height)
                              : SIZE{windowed_.right - windowed_.left, windowed_.bottom - windowed_.top};
        int left = windowed_.left, top = windowed_.top;
        if (before != WindowMode::kWindowed && !background_) {
            // Back to where it was, on the screen even if its size grew meanwhile.
            const RECT work = monitor_of(hwnd_).rcWork;
            left = std::max(work.left, std::min<LONG>(left, work.right - size.cx));
            top = std::max(work.top, std::min<LONG>(top, work.bottom - size.cy));
        }
        SetWindowPos(hwnd_, background_ ? HWND_BOTTOM : HWND_NOTOPMOST, left, top, size.cx, size.cy, flags);
        return;
    }
    if (mode == WindowMode::kFullscreen && !background_) {
        // ponytail: a real mode switch under a borderless window instead of Direct3D's exclusive device; make the
        // device exclusive if a card ever needs it for its frame rate.
        const MONITORINFOEXA monitor = monitor_of(hwnd_);
        DEVMODEA wanted = {};
        wanted.dmSize = sizeof(wanted);
        wanted.dmPelsWidth = static_cast<DWORD>(width_), wanted.dmPelsHeight = static_cast<DWORD>(height_);
        wanted.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        const bool chosen = width > 0 && height > 0;
        display_changed_ = chosen && ChangeDisplaySettingsExA(monitor.szDevice, &wanted, nullptr, CDS_FULLSCREEN,
                                                              nullptr) == DISP_CHANGE_SUCCESSFUL;
    }
    SetWindowLongPtrA(hwnd_, GWL_STYLE, kFullStyle | WS_VISIBLE);
    const RECT screen = monitor_of(hwnd_).rcMonitor;
    SetWindowPos(hwnd_, background_ ? HWND_BOTTOM : HWND_TOP, background_ ? re::kBackgroundPos : screen.left,
                 background_ ? re::kBackgroundPos : screen.top, screen.right - screen.left, screen.bottom - screen.top,
                 flags);
}

void Window::release_mouse() {
    if (confined_) ClipCursor(nullptr);
    confined_ = false;
}

void Window::confine(bool wanted) {
    if (!hwnd_) return;
    if (!mouse_capture_wanted(wanted, armed_, GetForegroundWindow() == hwnd_, IsIconic(hwnd_) != 0, background_)) {
        release_mouse();
        return;
    }
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&rc), 2);
    RECT now = {};
    if (!confined_ || !GetClipCursor(&now) || !EqualRect(&now, &rc)) confined_ = ClipCursor(&rc) != 0;
}

void Window::run(std::function<void()> paint, std::function<void(const Input&)> input, std::function<bool()> idle) {
    paint_ = std::move(paint);
    input_ = std::move(input);
    idle_ = std::move(idle);
    InvalidateRect(hwnd_, nullptr, FALSE);
    MSG msg;
    while (hwnd_ && !error_) {
        if (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        } else {
            try {
                if (!idle_ || !idle_()) WaitMessage();
            } catch (...) {
                error_ = std::current_exception();
            }
        }
    }
    // Also after a throw: with paint_ left, ~Window posts WM_QUIT, which closes the error box of main at once.
    paint_ = nullptr;
    input_ = nullptr;
    idle_ = nullptr;
    rethrow();
}

bool Window::is_open() const {
    return hwnd_ != nullptr;
}

void Window::pump(std::function<void(const Input&)> input) {
    input_ = std::move(input);
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        if (error_) break;
    }
    input_ = nullptr;
    rethrow();
}

LRESULT CALLBACK Window::proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        reinterpret_cast<Window*>(create->lpCreateParams)->hwnd_ = hwnd;
    }
    // Larger than the monitor is allowed, for pictures at 4K. Comes before WM_NCCREATE.
    if (msg == WM_GETMINMAXINFO) {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMaxTrackSize = info->ptMaxSize = {16384, 16384};
        return 0;
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (!self || !self->hwnd_) return DefWindowProcA(hwnd, msg, wp, lp);
    // A C++ exception cannot pass the system's frame below this: the process would die without a word.
    try {
        return self->handle(msg, wp, lp);
    } catch (...) {
        if (!self->error_) self->error_ = std::current_exception();  // the first one is the cause
        return 0;
    }
}

// A move of the mouse or a press or release of its left button.
void Window::mouse(UINT msg, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN) armed_ = true;
    if (msg == WM_LBUTTONUP) ReleaseCapture();
    if (!input_) return;
    const auto kind = msg == WM_MOUSEMOVE     ? Input::Kind::kMove
                      : msg == WM_LBUTTONDOWN ? Input::Kind::kPress
                                              : Input::Kind::kRelease;
    if (kind == Input::Kind::kPress) SetCapture(hwnd_);
    input_({kind, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))});
}

void Window::key_down(WPARAM wp, LPARAM lp) {
    if (wp == VK_ESCAPE) {
        if (input_)
            input_({Input::Kind::kEscape, 0, 0, 0, 0, keys::kEscape, (lp & (1 << 30)) != 0});
        else
            DestroyWindow(hwnd_);
    } else if (input_) {
        input_(
            {Input::Kind::kKey, 0, 0, 0, 0, static_cast<int>(wp), (lp & (1 << 30)) != 0, GetKeyState(VK_CONTROL) < 0});
    }
}

// false: for the window's own handling.
bool Window::system_key_down(WPARAM wp, LPARAM lp) {
    if (wp == VK_F10) {
        if (input_) input_({Input::Kind::kKey, 0, 0, 0, 0, keys::kF10, (lp & (1 << 30)) != 0});
        return true;
    }
    // Alt+Enter, once however long it is held (bit 29: Alt, bit 30: repeated).
    if (wp != VK_RETURN || !(lp & (1 << 29))) return false;
    if (!(lp & (1 << 30))) {
        if (mode_ == WindowMode::kWindowed)
            set_mode(full_, full_width_, full_height_);
        else
            set_mode(WindowMode::kWindowed, 0, 0);
        if (changed_) changed_();
    }
    return true;
}

void Window::activate_app(bool active) {
    if (!active) {
        release_mouse();
        restore_display();
        ShowWindow(hwnd_, SW_MINIMIZE);
    } else {
        PostMessageA(hwnd_, kEnterFullscreen, 0, 0);
    }
}

LRESULT Window::handle(UINT msg, WPARAM wp, LPARAM lp) {
    const HWND hwnd = hwnd_;
    switch (msg) {
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            if (paint_) paint_();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            mouse(msg, lp);
            return 0;
        case WM_RBUTTONDOWN:
            armed_ = true;
            if (input_) input_({Input::Kind::kCancel});
            return 0;
        case WM_MOUSEWHEEL:
            if (input_) {
                // Precision touchpads send fractions of a notch.
                wheel_ += GET_WHEEL_DELTA_WPARAM(wp);
                const int notches = wheel_ / WHEEL_DELTA;
                wheel_ -= notches * WHEEL_DELTA;
                if (notches) input_({Input::Kind::kWheel, 0, 0, 0, notches});
            }
            return 0;
        case WM_CHAR:
            if (input_ && wp != VK_ESCAPE)
                input_({Input::Kind::kChar, 0, 0, static_cast<char>(wp), 0, wp == '\r' ? keys::kReturn : 0,
                        (lp & (1 << 30)) != 0});
            return 0;
        case WM_SETCURSOR:
            if (input_ && LOWORD(lp) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KEYDOWN:
            key_down(wp, lp);
            return 0;
        case WM_KEYUP:
            if (input_) input_({Input::Kind::kKeyUp, 0, 0, 0, 0, static_cast<int>(wp)});
            return 0;
        // F10 comes as a system key. Handed on it would open the window's own menu, which then takes the arrows.
        case WM_SYSKEYUP:
            if (wp != VK_F10) return DefWindowProcA(hwnd, msg, wp, lp);
            if (input_) input_({Input::Kind::kKeyUp, 0, 0, 0, 0, keys::kF10});
            return 0;
        case WM_SYSKEYDOWN:
            return system_key_down(wp, lp) ? 0 : DefWindowProcA(hwnd, msg, wp, lp);
        case WM_SYSCHAR:
            return wp == VK_RETURN ? 0 : DefWindowProcA(hwnd, msg, wp, lp);  // no beep
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) release_mouse(), armed_ = mode_ != WindowMode::kWindowed;
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KILLFOCUS:
        case WM_ENTERSIZEMOVE:
            release_mouse();
            armed_ = mode_ != WindowMode::kWindowed;
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_ACTIVATEAPP:
            // Full screen gives the desktop back while another program is in front.
            if (mode_ == WindowMode::kFullscreen && !background_) activate_app(wp != 0);
            return 0;
        case kEnterFullscreen:
            if (mode_ == WindowMode::kFullscreen) {
                ShowWindow(hwnd, SW_RESTORE);
                set_mode(mode_, width_, height_);
            }
            return 0;
        case WM_DESTROY:
            release_mouse();
            restore_display();
            hwnd_ = nullptr;
            if (paint_) PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

}  // namespace startopia
