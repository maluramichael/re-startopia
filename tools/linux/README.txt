re-startopia for Linux

A new engine for StarTopia (2001). You need your own installed copy of the
game, with its data, missions and text folders.

1. Unpack the archive into a folder you can write to.
2. Put your StarTopia installation in a folder named app next to the programs,
   or choose the installation folder in the launcher.
3. Run ./re-startopia-launcher and press Play.

To start the engine directly, run ./startopia -data /path/to/StarTopia.

The launcher writes startopia.ini beside the programs. Profiles and saves
live in ~/.local/share/re-startopia (or under $XDG_DATA_HOME when set).
Attach startopia.log from beside the programs when you report a problem.

The x86_64 download needs glibc 2.28 or newer and an X11 or Wayland desktop.
SDL2 is built in. The game uses the software renderer. The launcher uses
zenity or kdialog for its folder picker. You can also type the path.

Manual and bug reports: https://github.com/maluramichael/re-startopia
Licences: LICENSE, NOTICE, OFL.txt and SDL2-LICENSE.txt
