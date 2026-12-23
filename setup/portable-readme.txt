RE Startopia (portable)
=======================

A new engine for StarTopia (Mucky Foot, 2001). It needs your own installed copy of the game and
does not change it.

1. Extract this folder anywhere you can write to (not into the StarTopia folder, not into
   Program Files). Do not run the exe from inside the zip. Windows XP or newer.
2. Start re-startopia-launcher.exe. "Game folder" below the box is the folder that holds
   data, missions and text; the launcher fills it in for a GOG or Steam installation.
3. Press Play.

Settings (startopia.ini) and the log (startopia.log) stay in this folder, player profiles and saved
games go to %APPDATA%\re-startopia. Nothing is written to the registry or the Start menu.

Without the launcher:
  startopia.exe -game "<StarTopia folder>"

Windows SmartScreen may warn about the unsigned files the first time: "More info", then
"Run anyway".

Bugs, questions: https://github.com/maluramichael/re-startopia
License: Apache-2.0, see LICENSE.txt and NOTICE.txt. The fonts of the launcher: OFL.txt.
