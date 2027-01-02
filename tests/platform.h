// What the tests need of the system: a folder for their files, and the graphics card to compare with.
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <re/test.h>

#include "gfx/image.h"
#include "gfx/renderer.h"
#include "platform/window.h"

// The renderer on the graphics card. nullptr: there is none here and nothing to compare. That is an error where every
// machine has one, and everywhere when OpenGL is there and the renderer still does not start.
inline std::unique_ptr<startopia::Renderer> card_renderer(startopia::Window& window) {
    std::string why;
    auto card = startopia::make_card_renderer(window, &why);
    if (card) return card;
#if defined(_WIN32) || defined(__APPLE__)
    const bool excused = std::getenv("CI") != nullptr;  // build servers have no graphics card
#else
    const bool excused = window.open_gl(nullptr) == nullptr;
#endif
    re::test::check(excused, std::string("renderer ") + startopia::kCardRenderer + " (" + why + ")");
    std::printf("not compared with the graphics card: %s\n", why.c_str());
    return nullptr;
}

// With the separator. The test frame gives every test program its own.
inline std::string temp_folder() {
#ifdef _WIN32
    char temp[MAX_PATH];
    re::test::check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    return temp;
#else
    const char* temp = std::getenv("TMPDIR");
    re::test::check(temp && *temp, "temp folder");
    return std::string(temp ? temp : ".") + "/";
#endif
}

inline std::string process_id() {
#ifdef _WIN32
    return std::to_string(GetCurrentProcessId());
#else
    return std::to_string(getpid());
#endif
}

#ifdef _WIN32
// A hidden run's window lies outside every monitor, where Windows gives it an empty visible region: GDI and Direct3D
// drop what is drawn into it. PrintWindow lends it a region for a moment (16 to 600 ms measured), so a picture of it
// showed the frames of such a moment, often an earlier one. Cloaked and then moved onto the primary monitor (0, 0),
// below all others, a window of this process keeps every frame and still nobody sees it. false: it stays where it was.
inline bool keep_what_is_drawn(HWND window) {
    using Set = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    using Get = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
    constexpr DWORD kCloak = 13, kCloaked = 14;  // DWMWA_CLOAK and DWMWA_CLOAKED, Windows 8 and later
    const HMODULE dwm = LoadLibraryA("dwmapi.dll");
    if (!dwm) return false;
    const auto set = reinterpret_cast<Set>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    const auto get = reinterpret_cast<Get>(GetProcAddress(dwm, "DwmGetWindowAttribute"));
    const BOOL on = TRUE;
    DWORD cloaked = 0;
    const bool hidden = set && get && SUCCEEDED(set(window, kCloak, &on, sizeof(on))) &&
                        SUCCEEDED(get(window, kCloaked, &cloaked, sizeof(cloaked))) && cloaked != 0;
    FreeLibrary(dwm);
    if (hidden) SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    return hidden;
}

// What the window of a hidden run shows, the performance display included. The game is DPI aware: measured from a
// process that is not, its client area comes scaled down by the display's scale, while PrintWindow still draws every
// pixel, so the picture held only its upper left part.
inline startopia::Image window_picture(HWND window) {
    startopia::set_dpi_aware();
    RECT rc = {};
    GetClientRect(window, &rc);
    startopia::Image out(rc.right, rc.bottom);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = out.w;
    info.bmiHeader.biHeight = -out.h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    const HDC screen = GetDC(nullptr);
    const HDC dc = CreateCompatibleDC(screen);
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ before = SelectObject(dc, bitmap);
    // 1: the client area, 2: also what Direct3D shows (PW_RENDERFULLCONTENT, Windows 8.1).
    const bool ok = PrintWindow(window, dc, 1 | 2) != 0;
    if (ok) std::memcpy(out.px.data(), bits, out.px.size() * sizeof(uint32_t));
    SelectObject(dc, before);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    re::test::check(ok, "the window can be captured");
    return out;
}
#endif

inline void make_folder(const std::string& path) {
#ifdef _WIN32
    CreateDirectoryA(path.c_str(), nullptr);
#else
    ::mkdir(path.c_str(), 0755);
#endif
}
