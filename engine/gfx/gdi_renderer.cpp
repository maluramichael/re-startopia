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

class SoftwareRenderer : public Renderer {
public:
    explicit SoftwareRenderer(Window& window) : window_(window) {}

#ifdef _WIN32
    const char* name() const override { return "gdi"; }
#else
    const char* name() const override { return "software"; }
#endif

    bool draw(const Image& tex, const re::ViewRect& dst, Image* shot) override {
        const WindowSize size = window_.client_size();
        if (size.w <= 0 || size.h <= 0) return false;
        if (frame_.w != size.w || frame_.h != size.h) frame_ = Image(size.w, size.h);
        blit_nearest(tex, dst, frame_);
        if (shot) *shot = frame_;
        if (const re::perf::Image* over = next_overlay(frame_.w, frame_.h))
            re::perf::blend(*over, frame_.px.data(), frame_.w, frame_.h, frame_.w);
        window_.show(frame_);
        return true;
    }

private:
    Window& window() const override { return window_; }

    Window& window_;
    Image frame_;
};

}  // namespace

std::unique_ptr<Renderer> make_gdi_renderer(Window& window) {
    return std::make_unique<SoftwareRenderer>(window);
}

}  // namespace startopia
