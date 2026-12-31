// What the engine itself writes in the menus, in the languages of the game. Everything else comes from the game's own
// text files.
#pragma once
#include <string>
#include <vector>

namespace startopia {

enum class OwnText {
    kWindow,
    kWindowed,
    kBorderless,
    kFullScreen,
    kSize,
    kAuto,
    kInterface,
    kLanguage,
    kManual,
    kCredits,
    kCount
};

// Windows-1252, like the game's files. language: the name of a folder in text/; English for one that is not known.
std::string own_text(OwnText id, const std::string& language);

// The language's name in itself; for one that is not known its folder.
std::string language_name(const std::string& language);

// The folders in text/ of an installation that hold a menu (FrontEnd.txt), by name.
std::vector<std::string> installed_languages(const std::string& game_dir);

// The language asked for, else the one of the ini, else English, else the first the installation has: not every
// edition has every language. A wish that cannot be met goes into the log.
std::string pick_language(const std::string& game_dir, const std::string& asked, const std::string& stored);

// The manual of the installation, empty if it brings none.
std::string manual_file(const std::string& game_dir);

}  // namespace startopia
