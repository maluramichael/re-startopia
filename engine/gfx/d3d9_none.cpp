// In place of d3d9_renderer.cpp where there is no Direct3D 9.
#include "gfx/renderer.h"

namespace startopia {

std::unique_ptr<Renderer> make_d3d9_renderer(Window&, std::string* why) {
    if (why) *why = "Direct3D 9 is part of Windows";
    return nullptr;
}

}  // namespace startopia
