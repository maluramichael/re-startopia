// re-startopia-launcher.exe: the launcher of anvil ("Big Box", docs/launcher.md there) with the controls of
// startopia.h. Play writes what was changed to startopia.ini beside the program and starts startopia.exe from the same
// folder. Switches for runs without a mouse: -data, -ini, -set <id>=<value>, -save, -play, -tab <page or number>, -shot
// <png>, -quit, -background, -dump, -size WxH, -scale N, and -shops <key> (tests): GOG and Steam below this key of the
// user.
#include <windows.h>

#include <cstdlib>

#include "startopia.h"

#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    re::launcher::ui::BoxView view(startopia::launcher::theme());
    startopia::launcher::Launcher launcher(startopia::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, __argc, __argv);
}
