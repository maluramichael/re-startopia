#include "gfx/bmp.h"

#include <windows.h>

#include <cstdio>

namespace startopia {

bool write_bmp(const std::string& path, const Image& image) {
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = image.w;
    info.biHeight = -image.h;  // top down
    info.biPlanes = 1;
    info.biBitCount = 32;
    const DWORD bytes = static_cast<DWORD>(image.px.size()) * 4;
    BITMAPFILEHEADER file = {};
    file.bfType = 0x4D42;  // "BM"
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + bytes;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(&file, sizeof(file), 1, f) == 1 && std::fwrite(&info, sizeof(info), 1, f) == 1 &&
                    std::fwrite(image.px.data(), 1, bytes, f) == bytes;
    return std::fclose(f) == 0 && ok;
}

}  // namespace startopia
