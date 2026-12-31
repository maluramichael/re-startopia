RE Startopia (portable)
=======================

A new engine for StarTopia (Mucky Foot, 2001). It needs your own installed copy of the game and
does not change it.

1. Extract this folder anywhere you can write to (not into the StarTopia folder, not into
   Program Files). Do not run the exe from inside the zip. Windows XP or newer.
2. Start re-startopia-launcher.exe. "Game folder" below the box is the folder that holds
   data, missions and text; the launcher fills it in for a GOG or Steam installation.
3. Press Play.

Settings (startopia.ini), the log (startopia.log), player profiles and saved games all stay in this
folder: profiles and games go into "user". Delete "user" (with what it holds) and they are read from
and written to %APPDATA%\re-startopia instead, as with the installed version. Coming from an older
portable version or from the installed one: your saved games are still in %APPDATA%\re-startopia,
copy what is in there into "user". Nothing is written to the registry or the Start menu.

Without the launcher:
  startopia.exe -data "<StarTopia folder>"

Windows SmartScreen may warn about the unsigned files the first time: "More info", then
"Run anyway".

Bugs, questions: https://github.com/maluramichael/re-startopia
License: Apache-2.0, see LICENSE.txt and NOTICE.txt. The fonts of the launcher: OFL.txt.
