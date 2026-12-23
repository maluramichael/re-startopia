// What the launcher and the setup both do with their windows.
#pragma once
#include <windows.h>

#include <string>

namespace startopia {

// The folder dialog of Windows; false if it was closed without a choice. COM has to be initialised.
bool pick_folder(HWND owner, const char* title, std::string& path);

// The window as it looks, written as a BMP, also while it lies outside every screen.
bool write_window_picture(HWND window, const std::string& path);

}  // namespace startopia
