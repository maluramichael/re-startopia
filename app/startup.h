// What the game needs to start and main() does not have to hold.
#pragma once
#include <memory>
#include <string>

#include "gfx/renderer.h"
#include "platform/window.h"

namespace startopia {

// kind is "d3d9", "gdi" or "auto": auto draws in software where Direct3D 9 is not usable, d3d9 throws then.
std::unique_ptr<Renderer> make_renderer(const std::string& kind, Window& window);

// The profiles file when no -profiles switch names one.
std::string default_profiles();

}  // namespace startopia
