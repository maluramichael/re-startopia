// One interface, two implementations: Direct3D 9 and a software blit shown with GDI. Both sample nearest at pixel
// centres, so they produce the same picture.
#pragma once
#include <windows.h>

#include <memory>
#include <string>

#include <vector>

#include <re/viewport.h>

#include "gfx/image.h"
#include "gfx/raster.h"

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
    // The same with a 3D scene. Without a graphics card it is drawn at its own size and scaled like a picture.
    virtual bool draw_3d(const std::vector<Triangle>& triangles, const re::ViewRect& dst, Image* shot) {
        Image frame(kSceneWidth, kSceneHeight);
        draw_scene(triangles, frame);
        return draw(frame, dst, shot);
    }
};

// nullptr and the reason in why when Direct3D 9 is not usable.
std::unique_ptr<Renderer> make_d3d9_renderer(HWND hwnd, std::string* why);
std::unique_ptr<Renderer> make_gdi_renderer(HWND hwnd);

}  // namespace startopia
