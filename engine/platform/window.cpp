#include "platform/window.h"

#include <stdexcept>

#include <re/background.h>

namespace startopia {
namespace {

const char kClassName[] = "StartopiaEngineWindow";

// Own pixels instead of the blurry upscaling of Windows at 125 % and more. Exists since Vista, so looked up.
void set_dpi_aware() {
    using Fn = BOOL(WINAPI*)();
    if (auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware"))) fn();
}

}  // namespace

Window::Window(const char* title, int client_width, int client_height, bool background) {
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

    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = {0, 0, client_width, client_height};
    AdjustWindowRect(&rc, style, FALSE);
    const int pos = background ? re::kBackgroundPos : CW_USEDEFAULT;
    hwnd_ = CreateWindowExA(background ? WS_EX_NOACTIVATE : 0, kClassName, title, style, pos, pos, rc.right - rc.left,
                            rc.bottom - rc.top, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("cannot create the window");
    if (background)
        SetWindowPos(hwnd_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else
        ShowWindow(hwnd_, SW_SHOW);
}

Window::~Window() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void Window::close() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void Window::run(std::function<void()> paint, std::function<void(const Input&)> input, std::function<bool()> idle) {
    paint_ = std::move(paint);
    input_ = std::move(input);
    idle_ = std::move(idle);
    InvalidateRect(hwnd_, nullptr, FALSE);
    MSG msg;
    while (hwnd_) {
        if (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        } else if (!idle_ || !idle_()) {
            WaitMessage();
        }
    }
    paint_ = nullptr;
    input_ = nullptr;
    idle_ = nullptr;
}

void Window::pump() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

LRESULT CALLBACK Window::proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            if (self && self->paint_) self->paint_();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            if (self && self->input_) {
                const auto kind = msg == WM_MOUSEMOVE     ? Input::Kind::kMove
                                  : msg == WM_LBUTTONDOWN ? Input::Kind::kPress
                                                          : Input::Kind::kRelease;
                if (kind == Input::Kind::kPress) SetCapture(hwnd);
                if (kind == Input::Kind::kRelease) ReleaseCapture();
                self->input_({kind, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))});
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (self && self->input_) self->input_({Input::Kind::kCancel});
            return 0;
        case WM_MOUSEWHEEL:
            if (self && self->input_) {
                // Precision touchpads send fractions of a notch.
                self->wheel_ += GET_WHEEL_DELTA_WPARAM(wp);
                const int notches = self->wheel_ / WHEEL_DELTA;
                self->wheel_ -= notches * WHEEL_DELTA;
                if (notches) self->input_({Input::Kind::kWheel, 0, 0, 0, notches});
            }
            return 0;
        case WM_CHAR:
            if (self && self->input_ && wp != VK_ESCAPE)
                self->input_({Input::Kind::kChar, 0, 0, static_cast<char>(wp)});
            return 0;
        case WM_SETCURSOR:
            if (self && self->input_ && !self->pointer_ && LOWORD(lp) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                if (self && self->input_)
                    self->input_({Input::Kind::kEscape});
                else
                    DestroyWindow(hwnd);
            }
            return 0;
        case WM_DESTROY:
            if (self) {
                self->hwnd_ = nullptr;
                if (self->paint_) PostQuitMessage(0);
            }
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

}  // namespace startopia
