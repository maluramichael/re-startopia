// One interface, two implementations: Direct3D 9 and a software blit shown with GDI. Both sample nearest at pixel
// centres, so they produce the same picture.
#pragma once
#include <windows.h>

#include <memory>
#include <string>

#include <re/viewport.h>

#include "gfx/frame.h"
#include "gfx/image.h"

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
        RECT rc = {};
        GetClientRect(window(), &rc);
        if (rc.right <= 0 || rc.bottom <= 0) return false;
        Image picture(rc.right, rc.bottom);
        compose(frame, picture);
        return draw(picture, {0, 0, picture.w, picture.h}, shot);
    }
    // Forgets the textures kept by the address of their picture. Call when a scene goes away.
    virtual void forget_textures() {}

private:
    virtual HWND window() const = 0;
};

// nullptr and the reason in why when Direct3D 9 is not usable.
std::unique_ptr<Renderer> make_d3d9_renderer(HWND hwnd, std::string* why);
std::unique_ptr<Renderer> make_gdi_renderer(HWND hwnd);

}  // namespace startopia
