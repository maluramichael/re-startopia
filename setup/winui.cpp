#include "winui.h"

#include <shlobj.h>

#include "gfx/bmp.h"

namespace startopia {

bool pick_folder(HWND owner, const char* title, std::string& path) {
    BROWSEINFOA info = {};
    info.hwndOwner = owner;
    info.lpszTitle = title;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE chosen = SHBrowseForFolderA(&info);
    if (!chosen) return false;
    char folder[MAX_PATH] = {};
    const bool ok = SHGetPathFromIDListA(chosen, folder) != 0;
    CoTaskMemFree(chosen);
    if (ok) path = folder;
    return ok;
}

bool write_window_picture(HWND window, const std::string& path) {
    RECT area = {};
    GetWindowRect(window, &area);
    Image picture(area.right - area.left, area.bottom - area.top);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = picture.w;
    info.bmiHeader.biHeight = -picture.h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ old = SelectObject(memory, bitmap);
    const bool printed = bitmap && PrintWindow(window, memory, 0);
    GdiFlush();
    for (size_t i = 0; printed && i < picture.px.size(); ++i)
        picture.px[i] = static_cast<const uint32_t*>(bits)[i] | 0xFF000000u;
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return printed && write_bmp(path, picture);
}

}  // namespace startopia
