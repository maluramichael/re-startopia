// Pictures for whoever looks, kept in the folder STARTOPIA_SHOTS names. Without it nothing is written.
#pragma once
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"

// Null without STARTOPIA_SHOTS. Ask before drawing a picture that is only there to be kept.
inline const char* shots_folder() {
    return std::getenv("STARTOPIA_SHOTS");
}

// Writes <folder>/<name>.bmp, the check fails with `what`.
inline void keep_shot(const std::string& name, const startopia::Image& picture,
                      const std::string& what = "write the picture") {
    if (const char* folder = shots_folder())
        re::test::check(startopia::write_bmp(std::string(folder) + "/" + name + ".bmp", picture), what);
}
