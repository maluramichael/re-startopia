// A folder that passes for StarTopia in the launcher and the setup.
#pragma once
#include <fstream>
#include <string>

#include "re/launcher/system.h"

// Every file they ask for, each with one byte: enough to install, not to play. root must exist.
inline std::string stand_in_game(const std::string& root) {
    namespace system = re::launcher;
    const std::string game = system::join_path(root, "game");
    for (const char* file :
         {"data/Screens/backdrop texture.tga.ddt", "data/Screens/loading screen.tga", "data/JohnTestFont1.tga",
          "data/Avatar/avatar.SSM", "data/sfx/music/menu.TFA", "missions/01/mish01.txt"}) {
        const std::string path = system::join_path(game, file);
        system::make_dirs(system::parent_dir(path));
        std::ofstream(path) << "x";
    }
    return game;
}
