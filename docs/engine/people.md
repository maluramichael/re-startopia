# Visitors, residents and their health

## Besucher und Bewohner

`world/peeps.cpp`. Salt Hogs und Greys kommen durch den Port, gehen wie die Scuzzer von Feld zu Feld und wählen nach ihren Bedürfnissen einen Raum oder das Biodeck ([What a peep does next](simulation.md#what-a-peep-does-next)): Toilette im Lavotron, Nahrung am Dine-o-Mat, Schlaf im Berth (so viele Plätze wie Kojen, betreten durch die Tür). Vor einem vollen Raum steht eine Schlange: ein Peep je Feld, in der Reihenfolge, in der sie ihren Platz erreicht haben. Ihr Kopf ist die Tür des Berth, sonst das Feld mitten vor der Vorderseite (+y des Modells), von dort geht sie gerade weg und um Hindernisse herum. Am Dine-o-Mat sieht man den Peep: Knopf drücken (`pressbutton`), kurz stehen, Essen nehmen (`getitem`). In das Lavotron und in eine freie Koje geht er hinein (`Walk`) und ist dort außer Sicht. Die Bedürfnisse sind die neun Spalten der Stimmungsdatei (mind, body, soul, love, nourishment, sleep, fun, toilet, drunkness), 0 bis 10000. Besucher gehen, wenn mind auf `CUTOFF_LEAVE` fällt oder das Geld für den nächsten Raum fehlt. Einstellen macht aus einem Besucher einen Bewohner, Feuern macht ihn wieder zum Besucher; im Bild wählt ein Klick auf den Peep ihn aus, darüber stehen Hire oder Fire.

| Regel | Beleg |
| --- | --- |
| Gelesen wird `moods in<NN>.txt`, die Mission überschreibt `missions/00` je Block und Art | Exe `0x4BE3F0`; `moods out` geht einen anderen Weg (`0x4BEEB0`) |
| Werte bei Ankunft `MOOD_AT_BIRTH`, je Sekunde `MOOD_INC_DEFAULT`, `MOOD_BAD_*` unter `CUTOFF_BAD_*`, beim Benutzen `MOOD_INC_LAVOTRONING`, `..._RESTING` (je Sekunde), `..._USE_VENDING_MACHINE` (einmal), dazu `MOOD_HIRED`, `MOOD_FIRED`, `MOOD_UNABLE_TO_LEAVE`, `MOOD_GONE_FOR_A_PISS` | Stimmungsdatei; welcher Block wann gilt, folgt aus den Namen und ist vermutet |
| Ankunft: `<art>_every` Sekunden im Schnitt, bis `<art>_max` | Exe um `0x4F4DA4` und `0x4210D0`; das Original würfelt, hier genau alle `every` Sekunden |
| Salt Hogs kommen, sobald der Plan des Lavotron da ist (`set salt_hog_every 10` im selben Block) | `mish01.txt`; das Skript selbst läuft noch nicht |
| Preis zum Einstellen: `PEEP_COST_HIRE_SCALER` x (skill + dedication + loyalty)² + 50 | Exe `0x432A60` |
| Skill, Dedication, Loyalty je 0 bis 5, gewürfelt bei der Ankunft: `rand % 22` mit Grenzen 6, 11, 15, 18, 20, niedrige Werte häufiger; das Skript (`place_peep ... skill N`) geht vor | Exe `0x435650`; der Startwert des Würfels ist hier fest, bei der Beförderung siehe unten |
| Im Lavotron und im Berth unsichtbar, am Dine-o-Mat Knopf, Warten, Nehmen | Exe `0x462B10`, `0x452760`, `0x47DF30` |
| Vorderseite von Dine-o-Mat und Lavotron | Tür des Lavotron-Modells; Blickrichtung am Automaten aus Exe `0x47DF30`, `0x42AA10` |
| Ein eingestellter Salt Hog ohne dringendes Bedürfnis arbeitet am Recycler, solange dort Müll wartet und ein Sammler läuft: bis zu vier zugleich, jeder an seiner Seite der Maschine. Je Durchgang nimmt er skill + 1 Stück, ihr Wert wartet auf den Schuss des Arms, siehe [Recycler](#recycler); dabei gilt `MOOD_INC_WORK` | Exe `0x43C8D0`, `0x46A540`, `0x46A820`, `0x46A8E0` |
| Ein Durchgang am Recycler (`fix`) dauert 6 Runden | Länge des Takes; `MOOD_INC_WORK` je Sekunde ist vermutet |
| Krank verliert ein Peep je Sekunde die Werte seiner Krankheit, siehe [Sick bay and diseases](#sick-bay-and-diseases) | Stimmungsdatei |
| Eine Behandlung dauert 9 + 10 x (6 - skill) Bilder zu 1/30 s und danach 50 Runden, kostet 50 E und bringt `MOOD_INC_CURING`; gesund ab `CUTOFF_ILLNESS` | Exe `0x477850`, `0x47A260` |
| Lebenslauf (`world/cv`): Zufall mit der Nummer des Peeps als Startwert; 1 von 50 hat einen eigenen Namen, sonst Name aus drei Teilen, ein bis drei Hobbys nach Gewicht, Planet, Vorstrafe | Exe `0x53ED30`, `0x53EE60`; `hobbies.nam` |
| Kosten der Beförderung: `PEEP_COST_HIRE_SCALER` x (3 x (Stufe + 1))² + 50, geteilt durch 10 | Exe `0x432A90` |
| Beförderung: Rang 0 bis 5, Beginn bei 0, nur für Bewohner; bringt `MOOD_HIRED` | Exe `0x431810` |
| Erwarteter Rang: ein Drittel von skill + dedication + loyalty, nie unter dem eigenen; je fehlendem Rang gilt `MOOD_INC_UNDERRANKED` | Exe `0x4329A0`, `0x4272A0`; der Takt von einer Sekunde ist vermutet |
| Bewohner lernen: alle 10 bis 20 Minuten steigt eines der drei Talente um 1, bis 5; der erste Zeitpunkt wird bei der Ankunft gewürfelt | Exe `0x4272A0`, `0x435650` |
| Schlange in gerader Linie, ein Feld je Peep | vermutet; wie das Original die Wartenden stellt, ist nicht gelesen |
| Besucher zahlen `ROOM_ENERGY_USE_COST_<Raumnummer>` in den Energiespeicher, Bewohner nichts | `build changers`, `docs/mechanik.md`; der Geldfluss in der Exe ist nicht gelesen |
| Geld bei Ankunft: Mitte zwischen `POOREST` und `RICHEST` | Stimmungsdatei; die Verteilung ist vermutet |
| Ein Platz am Dine-o-Mat und im Lavotron, 24 Runden am Automaten, ein Feld in zwei Runden, ohne Ziel ein Spaziergang | vermutet |

### Vergnügungsdeck

Tasten 1 und 2, die Deckknöpfe und die Ringe der Karte wechseln das Deck; das Skript sperrt und öffnet es (`disallow decks`, `allow decks`). Boden aus `data/flooring/pleasure deck`, Rumpf `data/hull2` (am Video abgelesen: helle Wand; welches Deck welchen der beiden Rümpfe lädt, ist in der Exe nicht gelesen).

| Regel | Beleg |
| --- | --- |
| Peeps und Scuzzer wechseln das Deck an einem Lift. Sie sind sofort drüben und kommen mit einer halben Drehung heraus. Auf dem neuen Deck erscheinen sie 16 Runden lang und tun so lange nichts, auf dem alten verschwinden sie 32 Runden lang | Exe `0x4638E0`, `0x423AB0`, `0x5CBA90`, `0x5CC0B0` |
| Verzerrung der Fahrenden (`station_mesh.cpp`, `suck`): nach oben wird die Figur zum Faden in die Länge gezogen, nach unten in den Boden gesaugt, beim Ankommen rückwärts; der verzerrte Teil wird dunkel. Der Ton der Fahrt fehlt | Exe `0x5CC200` |
| Ein Raum auf dem anderen Deck zählt nicht als weiter entfernt: `ROOM_SCORE_DISTANCE_FOR_CHANGE_DECK` steht in keiner Datei und ist in der Exe 0 | Exe `0x433300` |
| Hotels: zwei Gäste im Motel, je drei in Space Inn und Palace, `MOOD_INC_HOTEL_ONE`, `_TWO` oder `_THREE` je Sekunde, bis der Schlaf voll ist. Wo die Zeile einer Rasse keinen Schlaf bringt (Gem Slug im Motel), geht niemand von ihr hin; das Original bewertet so ein Haus mit null | Exe `0x45F850`, `0x4600C0`, `0x784C1C`; Moods-Datei |
| Tür des Space Inn: eine runde Schale, die sich um 180 Grad um ihre Achse dreht. Tür des Palace: zwei Flügel, die um ihre Breite zur Seite fahren. Beide haben 4 Fenster und 4 Abteile. Angenommen: wo der Gast hinläuft (aus den Meshes) | Exe `0x625D10`, `0x626230` |
| Tür der Hotels (Motel): öffnet in 5 Runden, der Gast geht hinein, sie schließt, er nimmt eines von 9 freien Abteilen; nach dem Schließen 7 Runden Pause. Die Hälften drehen sich um 180 Grad, die obere fährt um ihre Höhe hoch, die untere in die Plattform. Fenster `roomNN` leuchtet (`windowon`), solange Abteil NN belegt ist, sonst `windowoff` | Exe `0x45FA70`, `0x4600C0`, `0x625670`; Werte `HOTEL_DOOR_OPEN_RATE`, `HOTEL_DOOR_DELAY` |
| Lavotron: die Lampe zeigt `refresh engaged`, solange jemand drin ist, sonst `refresh vacant`. Die Tür bewegt sich nicht | Exe `0x626D70` |
| Laden: drei Kunden, 80 Runden, dann einmal `MOOD_INC_SHOPPING_*`. Bestand `SHOP_MAX_STOCK_LEVEL_*`; ist er leer, füllt ihn der nächste Kunde: zuerst mit einer Kiste aus dem Musterpuffer (General Store Nahrung, Musikladen Luxusgüter), die dabei verbraucht wird und keine Energie kostet, sonst für `SHOP_STOCK_RECHARGE_COST_*` aus dem Speicher (`engine/world/shop.cpp`) | Belegt: Exe `0x475B80`, `0x476F60`, Art der Kiste `0x475550`, Kiste `0x475E10`, `0x403F60`, Energie `0x476080`. Bezahlt wird am Ende. Noch anders als in der Exe: dort ist ein neuer Laden leer und nimmt schon beim Aufstellen eine Kiste (`0x475720`), und Energie füllt nur ein Stück auf einmal (`0x475EE0`) |
| Ladendiebstahl: ein Krimineller geht mit der Wahrscheinlichkeit Verbrechen / 255 ohne zu zahlen. Gerufen werden nur Polizeidroiden in Hörweite (bei einem Angestellten auf dem ganzen Deck), die Sicherheitszentrale würfelt nicht | Exe `0x476F60`, `0x433F70` |
| Love Nest: offen nur mit einer angestellten Siren auf dem Sessel, je Liebesbank ein Gast, ohne Bank einer | Exe `0x464400`, `0x464490` |
| Parkbank und Laterne sind Zierde | vermutet: die Tuningdatei hat für sie keinen `MOOD_INC`-Wert |

Offen: die übrigen Räume des Decks.

Offen: Greys kommen in Mission 1 erst in der zweiten Etappe (`set grey_every 20`), die ohne Skript nicht erreicht wird. Drunkness hat noch keinen Raum, Soul nur den Star Temple. Die Türen von Lavotron und Koje bewegen sich nicht, die Lifte sind stumm. Außerhalb der Schlange teilen sich Peeps beim Gehen ein Feld.

## Arrivals at the port

The ports of a player share two queues (`world/port.cpp`). A `place_peep` with coordinates takes effect immediately. Without coordinates the script adds a guest description to the priority queue (`0x4375B0`). Interval visitors join the standard queue by race (`0x4372B0`). The script reads the length of the priority queue as `portqueuepriority` and that of the standard queue as `portqueuestandard` (`0x4F4F17`, `0x4F3EB0`).

For each free place, the port draws a race in proportion to the number waiting (`0x4DCE60`). It takes the oldest script guest of the chosen race. Only when that queue is empty does it draw regular visitors, skipping those whose race has reached its limit (`0x437410`, `0x4210D0`).

A working port takes up to four guests and counts them as arrivals when it loads (`0x468040`, `0x4683C0`). It starts lowering on the 16th round and takes 40 steps of 16 units to cover 640. After those 55 rounds it waits for the places to clear. On the way back the doors start closing on round 20 and take 32 steps, so the return takes 51 rounds. Two loads are at least 108 rounds apart.

`assumption:` Guests step onto free cells beside the port, so the places clear in one round. The engine keeps its fixed arrival intervals and saves both queues and the time left on each port.

## Recycler

`world/recycler.cpp`. Alles, was der Spieler aus dem Puffer auf den Recycler legt, ist weg und wartet dort als Stückzahl und Wert (`Room::units`, `value`), auch wenn der Raum gerade keine Energie hat. Der Arm (`Arm`) bringt die Energie zum Sammler: `World::swing` rechnet je Runde 16 Schritte.

| Regel | Beleg |
| --- | --- |
| Stück je Art: Tote, Scuzzer und Möbel 20, Müll 1, Ware und Unbekanntes 10, verdorbene Ware 5; Pläne, Technologie und Scuzzerkisten Wert / 200, das kann 0 sein | Exe `0x46B480` |
| Wert: `RecycleValue` von Raum, Möbel, Scuzzer oder Art des Toten, Technologie wie ihr Raum, Ware Listenpreis x `CARGO_BUILD_GENERIC_PERCENT` | Exe `0x408E70` bis `0x408ED0`, `0x409140`; die Tabelle `0x7EADB0` füllt `0x46A099` |
| Je Durchgang eines Salt Hogs geht die Klappe seiner Seite einmal auf und zu: 64 Schritte, je Runde einer, beim ersten Mal auf mit zweien. Ist sie zu, gilt das als ein Schuss | Exe `0x46B450`, `0x46A8E0` |
| Der Arm dreht sich zum Sammler, zielt 12 Runden und schießt; dabei kommt alles an, was wartet. Dann 40 Schritte Pause, und ohne weiteren Schuss zurück in die Ruhelage | Exe `0x46A8E0` |
| Welchen von mehreren Sammlern er nimmt: hier den ersten, der läuft | vermutet |
| Flamme an der Mündung: drei Kegel mit `specialfx/cloudcircular.tga`, die Helligkeit wächst beim Zielen | Exe `0x61C15C`, `0x648EA0`; Aufnahme des Originals |
| Der Schuss fliegt 10 Runden bis 512 über den Boden des Sammlers und zieht Funken nach | Exe `0x60A280`; das Verblassen der großen Funken ist vermutet |
| Der Müllberg hebt sich mit der Stückzahl, höchstens um 345 | Exe `0x61BC10` |

Kriminelle: Ankommende sind es zu `PEEP_CRIMINAL_PROBABILITY` Prozent, `place_peep ... criminal` immer, die Stufe wird gewürfelt (1 bis 127, Exe `0x435650`). Vor jeder Arbeit ist es mit Stufe / (`CRIMINAL_DOES_A_CRIME_EVERY_X_SECONDS` x 5) ein Verbrechen (`0x428010`). Der Salt Hog, auch ein Besucher, behält dann die Hälfte (`0x43C8D0`): sie wird ihm aus dem Energiespeicher ausgezahlt, und nur die andere Hälfte geht an den Arm. Der Station bleibt davon also nichts, wie im Original.

Nicht gebaut: der Diebstahl in der Fabrik und die Verbrechen der anderen Arten; die Geräusche des Arms.

## Sick bay and diseases

`World::attend`, `bay_for` and `bay_place` in `world/peeps`. Read in the original: whoever has a disease or a body below `CUTOFF_ILLNESS` goes to a sick bay, a hired Grey without a need of its own goes to a free diagnosis unit (`health_charts`). A patient takes one with a doctor, else a couch; from the couches the weakest goes first. Without a sick bay to go to, or without a doctor at work in one, the ill carry on like anybody and leave when fed up: the original's choice of a room (`0x4272A0`, `0x433300`) asks for no disease, and the low mood is looked at first. Whoever stands about ill would chat all day and start an epidemic.

| Rule | Source |
| --- | --- |
| Diseases have the numbers 1 to 12 of the exe's own list, `infected 5` is the cold. Each lowers the values by its `MOOD_INC_DISEASE_*` a second | exe `0x5C44D0`, mood file |
| The doctor calls the droid down beside itself, types at it 6 - skill times (10 frames of 30 a second each), then it hovers over the patient's head and works for 50 rounds, the flight included. The patient is let go once the droid is home again; if doctor or patient are gone it breaks off (`World::tend` in `world/sickbay`) | exe `0x41A190` |
| Without a doctor at one of its pieces a sick bay has no place for a patient. Who waits on a couch gets up when the last doctor goes, who stands at a piece goes when its own doctor does. Untreated the ill die, or leave when fed up. Who finds no place takes `MOOD_FULL_ROOM`. In the original a bay without a doctor only scores half (`ROOM_SCORE_NO_WORKER`), so some try it and are turned away; here nobody sets off for one | exe `0x478F20`, `0x4796E0`, `0x426D40`, `0x433300` |
| The droid waits 384 above the middle of the charts and stands 160 high beside the doctor, 128 towards the wall. It flies in four steps a round, each a sixteenth of the way left and at most 10 units | exe `0x4786D0`, `0x49EE90` |
| Then `MOOD_INC_CURING`; with a body of `CUTOFF_ILLNESS` or more the patient is cured and pays 200, else `MOOD_BAD_CURE` and it comes again. Residents pay nothing | exe `0x4796E0`, price `0x46C700` |
| Before that, whoever is still too weak goes on with its doctor to a free piece for the hard cases and is given `MOOD_INC_CURING` there again: `dispenser`, `medi_bed` or `x_ray_machine` (`World::go_on`). The doctor works 6 - skill times, 15 frames at the bed and 18 at the other two. Supplies and price count once a visit | exe `0x478F20`, `0x41A190`; that they take the next one in the list is assumed |
| The player can put these three up once their plan is known, from a `furniture_plan_crate` of a trader or from the script (`World::can_furnish`) | script, trader lists |
| The unit is `monitor` with the flying droid `medterminal`, both of `sickbay double.SSM`; `medidroid.SSM` is the Medi Bed. Each piece has a red plate for the patient and a yellow one for the doctor | exe `0x5DD250`; the plates from the models and recordings |
| A visitor whose mood is above six tenths adds what is above as a share of the price, in every room that costs something | exe `0x426810` |
| A price other than the first one changes the mood of the visitor who pays it (`MOOD_COSTS_DOUBLE`, `MOOD_COSTS_ZERO`) | exe `0x426810`, moods file |
| A medical crate lasts for 20 treatments. If the sick bay has none, it takes one from the pattern buffer, else each treatment costs 50 energy. Without that energy too the patient is cured all the same and pays nothing | exe `0x47A260` |
| A body below `CUTOFF_DIE` is death | exe `0x430ED0` |
| The numbers after `infected` say which transports a peep belongs to; `curedsofar`, `deathssofar`, `arrivalssofar` and `departuressofar` count each apart | script and exe |
| Values at arrival lie at random between `MOOD_AT_BIRTH` and `MOOD_AT_BIRTH2`, the script's `mood` goes before them | exe `0x4BCFA0` |
| A trader's stock: percent and pieces drawn from the ranges of its list, what is essential once, the rest by the ratios | exe `0x57BDC0`; the surcharge column as percent is assumed |

Assumed: price of a medical crate (1000), that the patient of the x-ray machine stands between its plates, where the counter of cures is on screen. Missing: plans of technology: they are left out of the stock.

## Takes a model lacks

`played_take` and `played_moment` in `formats/pose`. Not every race has every take, and some have one under another name.

| Rule | Source |
|---|---|
| A take is set without asking whether the model has it. A missing one shows the first frame of the file; played once, it is over after a round and the peep stands | exe `0x42CDC0`, `0x5B7490`, `0x5BB580` |
| A take is known by the start of its name, some by a second name as well; the first in the file counts. So the salt hog dances `dancing`, the Kasvagorian, the Karmarama and the Turakken wait at a counter in `baridle01`, the grey drinks `drinking` and not its later `drink` | exe `0x5B9790`; the files |
| Kasvagorian at the vendor: its file spells the take `getitiem`, so it shows the first frame for a round and stands | exe `0x47DF30`; the file |
| Gem slug in the sick bay: on the couch and on the bed the first frame for as long as it is there | exe `0x4796E0`; the file |
| Passed out at a table: the original looks for a take for sleeping drunk. The Kasvagorian has none and holds the first frame of `drunkgetup` | exe `0x450E00` |
| Cowering is one of the few it asks for first: gem slugs and penance suits go on standing | exe `0x42DDC0` |
| Only vermin climb out of the floor, only a memau eats, only salt hogs work at the recycler and the factory. Their models have the takes | exe `0x44E140`, `0x41DB40`, `0x43C870` |

Left out: the original lets a memau chat, in the first frame of its file, for it has no `talk` and no `listen` (exe `0x424720`, `0x424690`). Here it never does.

## Contagion and vermin

`world/contagion`. Its dice are the world's own (`World::chance_`), so that nothing else shifts when somebody chats.

| Rule | Source |
| --- | --- |
| Who has had nothing to do for 100 rounds chats with a neighbour of whom the same holds, for 30 to 59 rounds, then waits as long | exe `0x428010`, `0x424720` |
| At the end each may catch what the other has, by the `Contagion` percent of the disease in the class data. A chat with vermin brings a disease drawn by `VerminRatio`, by `DISEASE_VERMIN_CHANCE` | exe `0x425230`, `0x49E410` |
| The skin shows the disease the stronger the weaker the body is, from 6000 down to 3000, and clears after the cure | exe `0x49DFD0`; `data/disease/<name>.tga` is added to the skin and then lit, each picture repeating 2 to 10 times over it. Alien spawn, cold and radiation sickness have no picture (exe `0x64D430`, `0x5C4B60`, `0x7493A8`) |
| Whoever dies of the exploding head bursts: each triangle of the figure flies its own way at 72, falls with 7 a round, lies and is gone after 64 rounds | exe `0x5C7660`; the fading is assumed |
| Litter and junk that lie for 120 to 183 s bring forth vermin, then every 360 to 423 s, at most `VERMIN_PER_SEGMENT_DECK` (25) a deck of a segment. The mission's `vermin_count` counts them | exe `0x41B2C0` |
| It climbs out of the floor, runs about and dives under again when its mind is used up | mood file |
| It stands, then runs to a spot up to four cells away in each direction, the near ones likelier | exe `0x429340`; that it decides once a second and goes straight at the spot is assumed |
| A memau (mission 8: a crate of Arona, content 20, or `place_peep memau`) is kept with the vermin. It eats litter until `MEMAU_TARGET_LEVEL`, does not chat (the original's does) and does not tire; the scripts count it as `memau_count`, not as vermin | exe `0x41D6D0`; one to a crate and the length of a meal are assumed |
| Of a hundred visitors who arrive, `DISEASE_DOCKING_CHANCE` come ill, with a disease drawn by `VerminRatio`. 10 in missions 3 and 6, 5 in mission 5, 0 in 1 and 2. Guests of the script never do | exe `0x435650` |
| A meal leaves a wrapper: the peep drops it on the next cell without anything on it, not before round 600 and at most `LITTER_PER_SEGMENT_DECK` (50) a deck of a segment. After a shop it holds on to the wrapper for 36 to 48 rounds first | exe `0x428410`, `0x47751E` |
| Every 8 rounds a peep with a wrapper looks around, mostly a square of 3 x 3 cells and now and then of up to 11 x 11. A litter bin there that nobody else is at gets the wrapper (10 E) | exe `0x428550`, `0x429630` |
| A litter bin needs no room: it stands where its crate is unpacked | exe, furniture table `0x7BD8C8` |
| A scuzzer empties a bin with more than `LITTER_BIN_WORTH_EMPTYING` (3) in it, all at once; if it is full already the contents are lost | exe `0x43F2F0`, `0x442020` |
| Scuzzers carry the dead off like rubbish, a body being worth its `RecycleValue` | exe `0x43F2F0`, `0x442020` |

Missing: the lid of the litter bin does not move (`LITTER_BIN_OPEN_RATE`). A full memau does not infect anybody, so no alien spawn comes of it.

The scripts' `room_count` is the built rooms of the player without benches, lamps and bins (assumed; the exe keeps a counter `Room_Count`).
