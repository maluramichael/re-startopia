#include "startup.h"

#include <algorithm>
#include <stdexcept>

#include <re/log.h>

#include "menu/internal_menu.h"
#include "platform/files.h"

namespace startopia {

std::string stored_renderer(const std::string& word) {
    const std::vector<const char*> known = renderer_choices();
    if (std::find(known.begin(), known.end(), word) != known.end()) return word;
    re::log_line("startopia.ini asks for the renderer %s, which this system does not have: auto", word.c_str());
    return "auto";
}

std::unique_ptr<Renderer> make_renderer(const std::string& kind, Window& window) {
    if (kind == "gdi") return make_gdi_renderer(window);
    if (kind != "auto" && kind != kCardRenderer)
        throw std::runtime_error("the renderer " + kind + " is not part of this system's build");
    std::string why;
    if (auto card = make_card_renderer(window, &why)) return card;
    if (kind != "auto") throw std::runtime_error(why);
    re::log_line("renderer %s not usable (%s), drawing in software", kCardRenderer, why.c_str());
    return make_gdi_renderer(window);
}

// In the player's folder: the installation is often not writable.
std::string default_profiles() {
    return user_folder() + "profiles.txt";
}

}  // namespace startopia
