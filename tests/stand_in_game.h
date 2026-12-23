// A folder that passes for StarTopia in the launcher and the setup.
#pragma once
#include <windows.h>

#include <fstream>
#include <string>

// Every file they ask for, each with one byte: enough to install, not to play. root must exist.
inline std::string stand_in_game(const std::string& root) {
    const std::string game = root + "\\game";
    for (const char* folder : {"", "\\data", "\\data\\Screens", "\\data\\Avatar", "\\data\\sfx", "\\data\\sfx\\music",
                               "\\missions", "\\missions\\01"})
        CreateDirectoryA((game + folder).c_str(), nullptr);
    for (const char* file : {"\\data\\Screens\\backdrop texture.tga.ddt", "\\data\\Screens\\loading screen.tga",
                             "\\data\\JohnTestFont1.tga", "\\data\\Avatar\\avatar.SSM", "\\data\\sfx\\music\\menu.TFA",
                             "\\missions\\01\\mish01.txt"})
        std::ofstream(game + file) << "x";
    return game;
}
