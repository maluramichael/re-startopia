// One interface, two implementations: Direct3D 9 (Windows only) and software, shown by the window (GDI, SDL). Both
// sample nearest at pixel centres, so they produce the same picture.
#pragma once

#include <memory>
#include <string>

#include <re/perf.h>
#include <re/viewport.h>

#include "gfx/frame.h"
#include "gfx/image.h"
#include "platform/window.h"

namespace startopia {

// Black target, then src scaled into dst (nearest, alpha ignored).
void blit_nearest(const Image& src, const re::ViewRect& dst, Image& target);

class Renderer {
public:
    virtual ~Renderer() = default;
    virtual const char* name() const = 0;
    // Clears the client area to black, draws tex into dst and shows it. shot, if given, gets the drawn frame.
    // false: nothing could be drawn (minimised, device lost).
    virtual bool draw(const Image& tex, const re::ViewRect& dst, Image* shot) = 0;
    // The same with a whole frame: a 3D scene and pictures over it. Without a graphics card it is composed in software.
    virtual bool draw_frame(const Frame& frame, Image* shot) {
        const WindowSize size = window().client_size();
        if (size.w <= 0 || size.h <= 0) return false;
        Image picture(size.w, size.h);
        compose(frame, picture, &scene_);
        return draw(picture, {0, 0, picture.w, picture.h}, shot);
    }
    // Forgets the textures kept by the address of their picture. Call when a scene goes away.
    virtual void forget_textures() { scene_ = {}; }
    // The performance display, to count every picture shown and to lie over it. Never part of a shot. It must
    // live as long as the renderer.
    void set_overlay(re::perf::Display* overlay) { overlay_ = overlay; }

protected:
    // Call once for every picture that is shown; nullptr if nothing is to be drawn over it.
    const re::perf::Image* next_overlay(int width, int height) {
        if (!overlay_) return nullptr;
        overlay_->frame();
        return overlay_->image(width, height);
    }

private:
    re::perf::Display* overlay_ = nullptr;
    SceneCache scene_;  // of the software path
    virtual Window& window() const = 0;
};

// nullptr and the reason in why when Direct3D 9 is not usable.
std::unique_ptr<Renderer> make_d3d9_renderer(Window& window, std::string* why);
// Software, called gdi on Windows.
std::unique_ptr<Renderer> make_gdi_renderer(Window& window);

}  // namespace startopia
