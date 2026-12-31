#include "start_log.h"

#include "menu/own_text.h"
#include "platform/files.h"

namespace startopia {

std::string log_head(const std::string& game_dir) {
    // Only the GOG release ships files of this name; a Steam copy and a disc cannot be told apart yet.
    std::string edition = "no GOG files (disc or Steam)";
    for (const std::string& file : files_in(game_dir))
        if (file.rfind("goggame", 0) == 0) edition = "GOG";
    std::string languages;
    for (const std::string& language : installed_languages(game_dir))
        languages += (languages.empty() ? "" : ", ") + language;
    return "RE Startopia " STARTOPIA_VERSION "\nsystem: " + system_name() + "\ngame folder: " + game_dir +
           "\nedition: " + edition + ", languages: " + (languages.empty() ? "none" : languages);
}

}  // namespace startopia
