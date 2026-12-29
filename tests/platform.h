// What the tests need of the system: a folder for their files, and whether Direct3D 9 is there to compare.
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <string>

#include <re/test.h>

#include "gfx/image.h"

#ifdef _WIN32
constexpr bool kHasDirect3d = true;
#else
constexpr bool kHasDirect3d = false;
#endif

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
// What the window of a hidden run shows, the performance display included.
inline startopia::Image window_picture(HWND window) {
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
