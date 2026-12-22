#include "gfx/renderer.h"

#include <algorithm>

namespace startopia {

void blit_nearest(const Image& src, const re::ViewRect& dst, Image& target) {
    std::fill(target.px.begin(), target.px.end(), 0xFF000000u);
    if (dst.w <= 0 || dst.h <= 0) return;
    for (int y = std::max(dst.y, 0); y < std::min(dst.y + dst.h, target.h); ++y) {
        const int sy = static_cast<int>((2LL * (y - dst.y) + 1) * src.h / (2LL * dst.h));
        for (int x = std::max(dst.x, 0); x < std::min(dst.x + dst.w, target.w); ++x) {
            const int sx = static_cast<int>((2LL * (x - dst.x) + 1) * src.w / (2LL * dst.w));
            target.at(x, y) = src.at(sx, sy) | 0xFF000000u;
        }
    }
}

namespace {

class GdiRenderer : public Renderer {
public:
    explicit GdiRenderer(HWND hwnd) : hwnd_(hwnd) {}

    const char* name() const override { return "gdi"; }

    bool draw(const Image& tex, const re::ViewRect& dst, Image* shot) override {
        RECT rc = {};
        GetClientRect(hwnd_, &rc);
        if (rc.right <= 0 || rc.bottom <= 0) return false;
        if (frame_.w != rc.right || frame_.h != rc.bottom) frame_ = Image(rc.right, rc.bottom);
        blit_nearest(tex, dst, frame_);
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = frame_.w;
        info.bmiHeader.biHeight = -frame_.h;  // top down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        HDC dc = GetDC(hwnd_);
        SetDIBitsToDevice(dc, 0, 0, frame_.w, frame_.h, 0, 0, 0, frame_.h, frame_.px.data(), &info, DIB_RGB_COLORS);
        ReleaseDC(hwnd_, dc);
        if (shot) *shot = frame_;
        return true;
    }

private:
    HWND window() const override { return hwnd_; }

    HWND hwnd_;
    Image frame_;
};

}  // namespace

std::unique_ptr<Renderer> make_gdi_renderer(HWND hwnd) {
    return std::make_unique<GdiRenderer>(hwnd);
}

}  // namespace startopia
