#include "startup.h"

#include <stdexcept>

#include <re/log.h>

#include "platform/files.h"

namespace startopia {

std::unique_ptr<Renderer> make_renderer(const std::string& kind, Window& window) {
    if (kind != "gdi") {
        std::string why;
        if (auto d3d9 = make_d3d9_renderer(window, &why)) return d3d9;
        if (kind == "d3d9") throw std::runtime_error(why);
        re::log_line("Direct3D 9 not usable (%s), drawing in software", why.c_str());
    }
    return make_gdi_renderer(window);
}

// In the player's folder: the installation is often not writable.
std::string default_profiles() {
    return user_folder() + "profiles.txt";
}

}  // namespace startopia
