// The films before the menu: the publisher's logo and the introduction, as the original shows them.
#pragma once
#include <string>
#include <vector>

#include "gfx/renderer.h"
#include "platform/window.h"

namespace startopia {

// In the folder Intro of the installation, in the order of the original.
const std::vector<std::string>& intro_films();

// Whether this ends a film or the credits, as in the original: either mouse button, Esc, Enter and space.
bool leaves_film(const Input& input);

// Shows these files one after the other, each as large as fits, with its sound. A click, Esc, Enter or the space bar
// goes on to the next, closing the window ends them all. A film that is missing or damaged is left out.
// seconds: after this time a film is left as if by a key, 0: never.
// level: the volume of their sound, 0 to 1.
// false if a film's sound did not reach the sound output.
bool play_films(const std::vector<std::string>& files, double seconds, Window& window, Renderer& renderer,
                float level = 1);

}  // namespace startopia
