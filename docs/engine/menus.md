# Menus, films, settings and saved games

## Front end

`menu/front_end` holds the screens (profiles, new and delete profile, main menu, quit question, missions, pause menu, saved games) and reacts to mouse and keys; it returns which button sound to play and, once a mission is started, its number. It knows nothing about windows, so tests click through it directly (mouse in design pixels, see [Windows and scaling](station.md#windows-and-scaling)). Options leads to buttons of our own: window, size, interface scale, language, manual and credits. Sandbox leads to the rules of a sandbox game: a box, a bar or a list per row, at the pixels of the original. Texts come from `text/<language>/FrontEnd.txt`, `Patch1.txt` and `option.txt`, our own ones from `menu/own_text` (see [Languages](#languages)). Profiles are one line each in `%APPDATA%\re-startopia\profiles.txt`: the name, a tab and how many missions of the campaign are won. A win opens the next mission of the profile, in the order of the campaign (folders 1, 2, 3, 11, 12, 5 to 9).

`menu/backdrop` draws what lies behind the widgets, as the original does: the flat picture `data/Screens/backdrop texture.tga.ddt` stretched over 640x480 (there is no 3D sky in the menus) and in front of it the whole avatar model `data/Avatar/avatar.SSM` through the rasteriser of `gfx/raster`. What looks like a station beside the screen is the avatar's own body.

- Camera: at the origin of the model, looking along -y with z pointing down, focal length 340 pixels (the original passes 217600 / screen width). A pixel is sampled at its whole coordinates.
- Each menu is one take of the avatar, held in its first frame: `rightarm1out` (profile, main menu, questions), `leftarm1out` (missions, the Load and Save screens), `rightarm2out` (name box, every Yes/No question), `fullscreenpanel` (sandbox rules). The screen the arm holds lands on the widgets without any fitting.
- Light: the three lamps of the file (position in the space of the joints, so y and z reversed; values 5 to 7 are the colour), diffuse per vertex. How strong each lamp is and the ambient light are fitted to the original's pictures; its own formula is not known. The lower inner bevel of the frame is brighter in the original.
- The glass (`screen.tga`) gets a dark gradient fixed to the lines of the picture.

**Animation** (`FrontEnd::set_animated`, `advance`; off in tests, on in the program). Measured with the oracle at 14 ms steps (main menu to missions, profile to new name, profile to main menu, the opening):

- The takes of the file between the holds are `<hold>toopen` and `opento<hold>` (`rightarm1outtoopen` 7 frames, `opentoleftarm1out` 10, `leftarm1outtoopen` 11 and so on; the holds are one frame). A change of screen that keeps the arm (profile to main menu, main menu to the quit question) only fades the buttons; a change of arm plays the old arm's `toopen`, then `opento` the new one.
- Buttons of the old screen fade out in about 0.07 s, the ship moves with the buttons gone, the new buttons fade in in about 0.07 s. Controls do not react meanwhile.
- The ship plays at about half the file's 30 frames a second (measured 15 to 17: the best-matching frame of the engine against the original's pictures runs at a slope of 0.97 once set to 15). Main menu to missions takes 1.27 s in the engine against about 1.2 s in the original. The poses agree by eye; the original may ease its start and end a little (not resolved).
- The opening: no motion of the ship, the picture comes up from black in about 0.85 s (brightness grows faster than linear, the engine uses `t^1.5`), the buttons in its last quarter second. Its start was not captured, the 0.85 s are the part after the first picture.
- Observed: the order of takes and the fades. Assumed: the exact speed curve, whether the original's time runs by clock or by frame (a run with 30 ms extra per frame took about twice as long, so it is not purely clock), the fade shape of the opening.

Fixed pixels of each screen are compared with the original in `front_end_click_to_mission_1`, whole pictures with `tools/oracle_compare.py` (the masks and what they hide are listed in `tools/oracle/masks.txt`).

## Films

`app/films` shows `Intro/eidos.bik` and `Intro/startopia.bik` before the menu, in the order of the original (`0x4AE4F0`, list at `0x78AD80`). Like there, either mouse button, Esc, Enter or space leaves the film that runs, and a missing one is left out. A film is fitted into the window, at 640x480 that is the original's place. The pictures follow the clock, the sound runs beside it in one piece; the second film is read while the first runs. Every film writes a line to the log: pictures and seconds of its sound that were mixed.

They play at a normal start into the menus only when `skip_intro=0` is in `startopia.ini`; a missing setting defaults to skipping them. The launcher's box and the F10 toggle are on by default. `-skipintro` skips them, while `-playintro <seconds>` shows them for a test (`app_plays_the_films`). Hidden runs without a saved setting keep skipping them; runs of one picture (`-shot`, `-quit`) and the autopilot leave them out.

The other five films (`credits3a`, `3b`, `3c`, `2`, `1`, without sound) belong to the background of the credits.

## Credits

`menu/credits` turns seconds into a picture and knows no window. Options starts them, `-credits <second>` too; either mouse button, Esc, Enter or space ends them, like a film. The original goes there by its game state 0x10: the "leave" button of the victory screen sets it (`0x58EC10`) if the mission was the last one of the campaign, folder 9 (`0x4DD9C0`, `0x513390`), and state 3, the main menu, follows. `ends_campaign` in `menu/front_end` does the same here; the autopilot ends with the won mission, so the step from the victory screen into the credits is tested only by its parts. That Options has a button for them is our own choice: its main menu has none.

From the exe (`Credits::Draw`, `0x49BAE0`):
- `credits.txt` is split at carriage returns. One tag may start a line: `<big>` (1.5 times), `<small>` (0.7 times), `<scene>` (a film starts once the line has come in).
- Time counts in rounds of 166 ms, 10 units of the plane each. A line takes 80 units times its scale and its number of rows, is drawn from 300 to 2000 units and wrapped at 280 pixels of the font (`titlefont1.tga`, cell 42) over its scale. The end is the first round after 200 without a line.
- The films stand behind the text between two black bars (290 of 480 rows), are uncovered from the left in their first 12 pictures and covered in their last 12. The order is `3a`, `3b`, `3c`, `2`, `1`, at the 1st, 3rd, 4th, 5th and 7th scene. Without a film 500 stars drift to the left.

Fitted, not read: the tilt (40 degrees) and height of the camera, from the places of five lines in a recording of the original. The exe takes them from a variable nothing writes statically.

### Opening scene

`menu/opening`: in English only, 84 seconds before the text; the second of `-credits` counts from its start. Only Esc leaves it, and with it the credits (the original allows that from the speech on, we do from the start).

From the exe (`Credits::Update` `0x49F640` states 0 to 4, `0x4A0280`, `0x4A0BB0`, `0x60F430`):
- Models `Portal/EndScene.SSM` and `Arona/arona.ssm`, both with their middle at x = y = 512. Lens 340 instead of 554.
- 512 steps turn the twelve petals of the dome (`portal part01`, turned by 1/12 each) into the floor and bring up the light. From step 256 on the doors slide apart by 320 and the lift rises by 640, one unit a step. Arona stands on it 25 higher. The steps are pictures of the original: 30 a second in a recording.
- Once the lift is up and the take `stand` ends, `talk` and the speech `aronaend.TFA` begin. The camera runs by the clock from there: nine moves between eleven places, eased by a cosine. At the end of the take two seconds fade to black.
- Sounds: `BACKGROUNDHUM` throughout, `StartRiser1`, `Riser1` as a loop while the lift moves, `Locked2`. The music from before fades while the light comes up.
- Light: no ambient light. Lamps as for the models of the station (5 x distance / range), the port's four green ones 1.5 times. A model gets at most eight lamps, those with the largest colour / distance (`0x5EEEE0`).

Measured in a recording, not explained: Arona is lit by the port's four white lamps, one green one and one of the model's own four. The rule above, as read, would choose others.

Left out: the soft shadow under Arona (a picture of 512 x 512 on the lift).

## Languages

The languages are the folders of `text/` that hold a `FrontEnd.txt`. Options goes through them and writes `language` to `startopia.ini`; the switch `-language` goes before the file, and a language the installation lacks becomes English. A mission keeps the language it was started in.

Only `English` holds every file. `Texts`, `Applications` and the menus therefore take each text a language lacks from English, and speech files as well: an installation can have German menus and English messages. `languages_lack_no_text` compares every text of the menus, of `interface.txt`, `GeneralMessages.txt` and missions 1 to 3 in every installed language.

What the engine itself writes in the menus stands in one table with a column per language, `menu/own_text.cpp`.

The manual is the `Manual.pdf` of the installation, opened in the system's own program (`open_document`); without the file the button is grey. Hidden runs open nothing.

## Performance display

Frames per second and frame time (anvil `re/perf.h`), off by default, `performance_display=small|detailed` or Ctrl+F11; there is no network game, so no latency. The renderer counts every picture it shows and lays the display over it: Direct3D 9 and OpenGL after the shot is read back, the software renderer after the shot is copied. Shots, videos and comparison pictures never have it, and `performance_allowed` keeps it off in hidden runs and under the autopilot. While it is on, menus that stand still are drawn all the time too.

## The menu behind F10

`menu/internal_menu` is our own, the original has none: the settings of the launcher as tabs (anvil `re/menu.h`) and, with `cheats=1` in `startopia.ini`, a teleporter. Its list is every folder of `missions/` that has a script (`FrontEnd::levels`). Nothing is carried from one mission to the next, so a jump only asks whether the mission starts as in a new game or with everything known and the energy full (`World::give_everything`). A mission reached by a jump opens nothing in the campaign. While the menu is open the mission is paused; the key that opened or closed it is swallowed until it comes up. F10 is a system key of Windows: the window keeps `WM_SYSKEYDOWN` and `WM_SYSKEYUP` of it, else the window's own menu would take the arrows. Hidden runs have no such menu unless `STARTOPIA_MENU_TEST` is set (`cheats`: with the teleporter), which is how `app_internal_menu_teleports` drives the game with posted messages.

## Pausenmenü

Esc in einer Mission öffnet das Pausenmenü auf dem Schiff der Menüs (`FrontEnd::pause`), Esc oder Back auf der ersten Seite führt zurück ins Spiel. Die Uhr der Mission steht dabei still (`StationPlay::escape`: `seconds()` friert ein, beim Schließen wird `since_` verschoben), Runden und Kamera laufen nicht, die Station bekommt keine Eingaben.

Belegt am Original (Orakel und Exe):

- Knöpfe wie im Hauptmenü: Save, Load, Options, Quit Mission, Quit StarTopia, Zurück-Pfeil (`0x596F70`). Die Zeile `ReplayMission` in `FrontEnd.txt` liest die Exe nicht: Restart Mission gibt es nur auf dem Endbildschirm der Mission.
- Beide Quit-Knöpfe fragen erst: Yes und No auf dem breiten Schirm, den auch das Namensfeld benutzt (`rightarm2out`), mit `General.SureYouWantToLeave` bzw. `General.Sure` (`0x5976C0`). Quit Mission führt ins Hauptmenü. Derselbe Schirm fragt beim Quit des Hauptmenüs, beim Löschen eines Profils und bei den Spielständen.
- Esc schließt das Menü von der ersten Seite, von Options und von der Nachfrage führt es auf die erste Seite zurück.
- Über allem blinkt `Interface.Paused` aus `interface.txt` in `titlefont1`, in den obersten 50 Zeilen mittig, schwarz umrandet, 2048 ms an und 2048 ms aus (`0x6AC3F0`).
- Das Menü kommt wie beim Spielstart aus dem Schwarz.

Unsere Abweichungen: Save und Load sind grau, solange nichts gespeichert werden kann (Sicht von außen). Options führt auf unsere Seite für Fenster und Oberfläche, das Original auf Video, Audio und Controls. Ohne Menüs (`-station`) beendet Quit Mission das Programm. Der Titel hat harte Kanten, im Original sind sie weich.

In den Menüs vor der Mission schließt Esc weiter das Fenster. Das Fenster meldet Esc als `Input::Kind::kEscape`, nur ohne Eingabefunktion schließt es selbst.

## Spielstände

Eigenes Format, nicht das des Originals. Eine Datei je Spielstand neben der Profildatei: `save-<Profil>-slot-<Name>.sav`, in beiden Namen sind alle Zeichen außer Kleinbuchstaben und Ziffern als `%xx` geschrieben (`FrontEnd::slot_file`). Die Mission steht in der Datei. Ältere Stände ohne Namen (`save-<Profil>-mission01.sav`) bleiben in der Liste, unter dem Titel ihrer Mission. Ohne Menüs (`-station`) liegen die Dateien im Spielerordner. Wer ein Profil löscht, löscht seine Spielstände mit.

**Die Seiten** (Orakel `tools/oracle/scenarios/saves.txt`, Exe `0x591910` Load, `0x59ABA0` Save):

- **Save** (nur Pausenmenü): Titel `Pause.SaveGame`, Delete, Liste, Feld für den Namen, Zurück und Weiter. Ein Klick auf eine Zeile füllt nur das Feld. Weiter (oder Enter) ist blass, solange der Name nicht taugt: leer, nur Leerzeichen, Punkt am Anfang oder Ende, eines von `" * / : < > ? \ |` (`0x4E1130`). Gibt es den Namen schon (Groß und klein gleich), fragt `Save.SlotExists`. Nach dem Speichern geht es zurück in die Mission, unten steht zehn Sekunden „Saved.“ (`0x56AD40`).
- **Delete** ist immer angeboten und fragt `Save.DeleteConfirm`, auch wenn es nichts zu löschen gibt: wie im Original.
- **Load** (Pausenmenü und „Play Saved Game“): Titel `Pause.LoadGame`, alle Spielstände des Profils, gleich welcher Mission. Zeile wählen, Weiter. In der Mission steht danach „Loaded.“.
- Angenommen, nicht belegt: höchstens 32 Zeichen je Name, die Liste nach Namen sortiert. Eigene Ergänzung: mehr als 12 Zeilen scrollen mit dem Mausrad oder einem Klick auf den Balken.

- **Aufbau:** `RESTSAVE`, Version (`kSaveVersion`), Mission, Startwert des Bodens, Regeln der Sandbox, Zustand, Prüfsumme (FNV-1a über alles davor). Eine beschädigte Datei oder eine andere Version wird abgelehnt, die laufende Mission läuft dann weiter.
- **Zustand:** Welt, Missionsskript (Variablen, abgeschaltete Blöcke, offene Meldungen, Händler), Stand des Meldungsfensters, Kamera, Missionsuhr. Was aus den Spieldaten kommt, steht nicht darin. Was die Hand hält (Blaupause, offener Grundriss), geht verloren, bezahlt ist davon nichts.
- **Eine Feldliste für beide Richtungen:** `core/archive.h` liest oder schreibt je nach Aufbau, `world/save.cpp` zählt die Felder auf. Ein neues Feld in `World`, `Room`, `Peep`, `MissionRun` und den anderen kommt dort dazu, dabei `kSaveVersion` erhöhen.
- **Probe:** `mission_1_goes_on_from_saved_games` (ebenso `mission_2_...`, zehn Minuten lang) lädt die Mission jede Sekunde neu und muss in derselben Runde mit demselben Zustand gewinnen wie ein Lauf ohne Unterbrechung. Felder, die in Mission 1 nichts bewirken (etwa der Verschleiß), fallen dabei nicht auf.
