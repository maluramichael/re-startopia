// What the game needs to start and main() does not have to hold.
#pragma once
#include <memory>
#include <string>

#include "gfx/renderer.h"
#include "platform/window.h"

namespace startopia {

// The renderer a line of startopia.ini asks for: "auto" for one this system does not have.
std::string stored_renderer(const std::string& word);

// kind is "d3d9", "gl", "gdi" or "auto": auto draws in software where the graphics card is not usable. The others throw
// when they are not, d3d9 outside Windows and gl on it too.
std::unique_ptr<Renderer> make_renderer(const std::string& kind, Window& window);

// The profiles file when no -profiles switch names one.
std::string default_profiles();

}  // namespace startopia
