# Simulation and economy

## Simulation

`world/world` holds the state of a played mission: rooms, scuzzers, portables, litter, energy, a round counter and per deck an occupancy grid of the whole ring (256 x 32 cells, 16 per segment). It knows no window and no renderer, a test steps it directly. The original runs its logic in rounds, 6 a second (see [oracle.md](../oracle.md)); the app catches up with the clock, at most ten rounds per picture, next to the 24 camera ticks. Chance in a round comes from seeded generators of `World` and nothing depends on the clock, so the same seed and the same steps give the same state.

`world/class_data` reads `missions/00/Class Data In00.txt` (`[ROOM x]`, `[PEEP x]`, `[FURN x]`) and `build changers in00.txt` (name, description, value), then the same files of the mission's folder, which hold what differs. The exe names only `Class Data In`; `Class Data Out.txt` beside it (other recycle values) is not read.

### Energy

Read from the exe (`0x4A2180`, `0x46F4B0`, `0x4A1410`, `0x455A80`, `0x4B0F10`, `0x4A2540`) and compared with the running original (`tools/oracle/scenarios/energy.txt`: mission 1 supplies 24800, what is available is that plus the store, the store drops by 25 each time).

- **Running costs are a budget, not a consumption.** A round starts with what is stored as available. Each room costs cells x `RunningCostPerMapSquare`; below zero it adds to what is available (collector 6x8 x -100 = 4800, node 2x2 x -5000 = 20000). Nothing of this changes the store.
- **Shortage:** rooms are served in the order of their priority. The first one whose cost is more than what is left gets nothing and leaves nothing for those behind it. A room's power level (0 to 255) moves by 8 a round, it works above 127: it fails after 16 rounds without energy.
- **Priority:** the sum over the collectors (16) and nodes (4) of the same deck of strength x 65536 / whole cells between the middles, x around the ring. The furthest rooms fail first.
- **Collector:** each working one holds 100000 (a sandbox 200000, 100000 or 50000 by its energy rule). What is stored beyond that drains by at most 40 a round.
- **Node** (the power booster): takes `COLLECTOR_NODE_SPEND` (25) from the store every `COLLECTOR_NODE_STORE` (30) of its seconds, the first time at once. Its second is seven rounds (next = round + 6, due when the round is later), so every 210 rounds. If the store does not have it, the node switches off.
- `COLLECTOR_CAN_STORE_THIS_MUCH` in the tuning file is not read by the exe, the 100000 are in the code.

Not built: what the mission script adds and takes (segment upkeep, energy from content visitors: script VM), the running cost of furniture, the cost per use of a room, the debt the original keeps when more is taken than is stored. Not read: in which order the original sorts rooms of equal priority.

## Building

Kisten, Musterspeicher und Räume (`world/world`, `world/hand`).

| Raum | Typnummer der Exe | Grundriss nach Norden (längs x quer) | Deck | Modell |
| --- | --- | --- | --- | --- |
| Port | 1 | 4 x 4 | Technik | `data/Portal/portal.SSM` |
| Energiesammler | 3 | 6 x 8 | Technik | `data/Collector/collector.SSM` |
| Power Booster | 4 | 2 x 2 | Technik, Vergnügung | `data/flag/flag.SSM` |
| Recharger | 12 | 1 x 1 | Technik, Vergnügung | `data/Charger/charger.ssm` |
| Dine-o-Mat | 13 | 3 x 3 | Technik, Vergnügung | `data/Vending/vending.SSM` |
| Lavotron | 24 | 2 x 3 | Technik, Vergnügung | `data/refresh/refresh.SSM` |
| Star Dock | | 14 x 10 | Technik | `data/DryDock/drydock.SSM` |
| Fabrik | | 7 x 10 | Technik | `data/Workshop/workshop.SSM` |

| Koje | 5 | frei, je Seite ab 3, Fläche höchstens 256 | Technik | `data/bunk/bunk double.SSM` |
| One-Star-Hotel (Motel) | 21 | 4 x 3 | Vergnügung | `data/Hotels/1star.SSM` |
| Two Star Hotel (Space Inn) | 22 | 6 x 5 | Vergnügung | `data/Hotels/2star.SSM` |
| Three Star Hotel (Palace Galactica) | 23 | 8 x 6 | Vergnügung | `data/Hotels/3star.SSM` |
| Music Shop | 26 | 3 x 4 | Vergnügung | `data/shops/shops.SSM`, Meshes `shop01` |
| General Store | 31 | 3 x 4 | Vergnügung | ebenda, `shop06` (aus der Reihenfolge der Typen, vermutet) |
| Love Nest | 39 | frei, ab 3 x 3 | Vergnügung | `data/Love/love.SSM` |
| Parkbank, Laterne | | 3 x 1, 1 x 1 | Vergnügung | `data/plaza/bench.ssm`, `streetlamp.ssm` |

Die Grundrisse stehen in der Raumtabelle der Exe (Einträge zu 0x41 Byte, der Name von Typ 1 bei `0x785F89`), die Grundflächen der Modelle (Mesh `below`) passen dazu. Eine Viertel- oder Dreivierteldrehung tauscht längs und quer. Die Maße in [mechanik.md](../mechanik.md) sind größer, weil sie den Rand mitzählen.

**Bauplatz** (`World::can_place`, Vorbild `0x46D520`): das Deck ist für den Raum erlaubt und nicht gesperrt; 1 <= x, x + längs <= 15, 1 <= y, y + quer <= 31; Grundriss samt einem Feld Rand teilt kein Feld mit dem Rand eines anderen Raums oder Lifts, der Grundriss liegt auf keinem anderen; keine Kiste darunter. Mit dem Original verglichen (`tools/oracle/scenarios/space.txt`, Orakel-Schritt `space`, 35 Fälle in Mission 1: Segmentwände, Deckenden, Sammler, Booster, Lifte, Deckerlaubnis).

Offen: ob das Original eine Kiste als Hindernis zählt, ließ sich nicht prüfen (im stummen Lauf legt es keine ab, und im Dekompilat von `0x46D520` steht keine Kistenprüfung). Nicht gebaut: die Prüfungen auf Personen, Wegpunkte und freie Seiten, und die Räume, die an eine Längswand müssen.

**Freier Grundriss (Koje):** zwei Klicks auf zwei Ecken, blau oder rot. Die Grenzen sind `ROOM_MIN_SIZE` (3) und `ROOM_MAX_SIZE` (16, als Fläche 16 x 16) aus `build changers`, geprüft wie in der Exe bei `0x472CF0`; Missionen setzen eigene Werte (Mission 1: 4 und 6). Mit dem Rand ist das allgemeine Minimum das bekannte 5 x 5. In der Raumtabelle stehen für die Koje außerdem 3 und 4; vermutlich sind das die Maße für den Computerspieler, sie werden nicht benutzt. 

**Gezeichneten Plan ändern** (Vorbild `0x5206C0` Klick, `0x522110` Ziehen, `0x520200` Verschieben; Tutorial 30 bis 35 und Handbuch S. 18): Nach dem zweiten Klick zeigt das Baufenster nur Accept und Decline. Ein Klick auf eine Kante oder Ecke nimmt diese Seiten an den Zeiger (auch ein Klick jenseits der Seite), ein Klick ins Innere den ganzen Plan; der nächste Klick legt ihn ab. Accept bestätigt den Plan, erst dann kommt die Möbelliste. Abweichung: das Original lässt auch einen roten Plan ablegen und sperrt erst Accept, hier bleibt er am Zeiger, bis er passt (wie beim Zeichnen).

**Fester Grundriss (Port, Lavotron, Dine-o-Mat und so weiter):** Der erste Klick legt die Blaupause nur ab, sie wartet auf Accept (Zustand `0x56`). Ein Klick an beliebiger Stelle nimmt sie wieder auf, dann hängt sie mit ihrer Mitte am Zeiger (`0x55`; belegt: `0x5206C0` und `0x520200`, Räume ohne das Bit `0x20` der Raumtabelle). Erst Accept baut, bei einer Bestellung aus dem Baumenü wird auch erst dann bezahlt; Decline verwirft ohne Kosten. Auch hier bleibt eine rote Blaupause am Zeiger, statt sich wie im Original ablegen zu lassen.

**Bogen beim Einrichten:** Solange ein neuer Raum eingerichtet wird, liegt sein blauer Bogen auf dem Boden, die Möbel stehen darüber (im Video des Tutorials 2 zu sehen). Er liegt wie jede Blaupause 10 Einheiten über dem Boden. Ein fertiger Raum, der wieder geöffnet wird, hat seinen eigenen Boden und bekommt keinen Bogen (Annahme).

**Einrichten:** Danach setzt man Kojen und Türen in den Plan, ein Klick auf ein Stück nimmt es wieder heraus, Accept baut, Cancel verwirft ohne Kosten. Eine fertige Koje öffnet der Knopf ihres Raumfensters wieder (Rechtsklick auf den Raum).

**Room window** (exe `0x54B950`, show `0x54C220`, update `0x54C5A0`; recording of tutorial 2): a right click on any room, a building site too, brings up its window; free furniture has none. Three slots on `32newmain`: power (left, not on the energy collector), edit contents (middle, only a finished room of free size; the cargo hold has its auction field there) and demolish (right, not on a star dock with a ship in it). The manual also lists repack and info, the window has no button for either. Demolish lights the two bars above the slots and the text line asks what will happen; the right bar leaves the room standing. The cargo hold and the factory share this window below their lists.

**Panels over the room window** (`RoomPanel::Show`, exe `0x54C220`, picks one by the number of the room type; only finished rooms, `SHOW_ROOM_PANELS_ON_BLUEPRINTS` is 0). Each lies 7 pixels right of the window (the price panel 6) and reaches 10 to 12 pixels down over it, as the recording of tutorial 2 shows.

| Rooms (type numbers) | Exe | Picture | What it shows | Engine |
| --- | --- | --- | --- | --- |
| Port 1, lavotron 24, love nest 39, numbers 18, 19, 25 and 32 to 36 | `0x557000` | `32berth` from y 164, 147 x 49 | price with arrows, two empty counters | built for port, lavotron, love nest |
| Berth 5 | `0x55A630` | `32berth`, 146 x 144 | sleeper of a pod with arrows to the next, text field, eject, price | built |
| Hotels 21 to 23 | `0x55BE20`, derived from the berth's | as the berth | the same for guests | built |
| Dine-o-mat 13 | `0x558560` | `32dino`, 146 x 128 | three food sources (energy, cargo, ore), two gauges, price | built |
| Sick bay 6, shops 26 to 31 | `0x5594D0` | `32manage-7` from 63/126, 146 x 70 | icon and gauge of the stock, price | built |
| Laboratory 7 | `0x560EC0` | `32room`, 146 x 253 | one button: the tech tree | built, it opens the [research chart](interface.md) (`world/tech_tree`) |
| Cargo bay 10 | `0x561600` | `32room`, 146 x 253 | the five kinds of cargo | built as a list |
| Factory 11 | `0x55D080` | `32room`, 146 x 253 | six rows of the queue and what it makes | built as a list |
| Types 14 and 16 and any not named | none or `0x5581B0` (16) | | | the engine has none of type 16 |

**Who sleeps** (`engine/world/hand_panels.cpp`, `vendor.cpp`): the berth's arrows go through all bunks, the motel's only to compartments with a guest (exe `0x55C430`). The picture is the race's `32portraitN` (N from 2 in the order of the races), in an empty bunk the noise `32portraitfuzz01` to `03`; below it stands the name, for hired aliens with a star for each rank. A bunk counts as empty until its guest has walked up to it (exe `0x55B710`). A click on the picture slaps the sleeper, see below. Its text field also draws name only (exe `0x55B200`).

**Slaps** (`World::wake`, `World::get_over_slap`, saved with the peep): a counter of rounds. Throwing a sleeper out adds `SLAP_PEEP_LEAVE_BERTH` (60, exe `0x4347C0`), each round takes 1 off and then cuts it to `SLAP_PEEP_MAXIMUM` (720, exe `0x430ED0`); no mission file names the two. While it is above 0 no bed keeps its guest: in a bunk it gets up in the next round (exe `0x452760`), in a motel it makes for the door (exe `0x4600C0`), and if it lies down again too soon it is up again at once. Nothing else reads the counter, and no mood row goes with it: what changes for the sleeper is that the rest (`MOOD_INC_RESTING`, `MOOD_INC_HOTEL_*`) stops. Not built: a demotion slaps too, with `SLAP_PEEP_DEMOTED` (180, exe `0x431810`), the engine has no demotion yet; and who pays after a slap, in the exe the guest of a berth does as it leaves and the guest of a motel does not, here both have paid on the way in.

**Food of the dine-o-mat** (exe `0x47D660`, `0x47DF30`): three switches, any number of them on, at first only the energy one. An empty food that is switched on fills itself with `VENDOR_MAX_*_LEVEL` servings: from the store for `VENDOR_ENERGY_COST`, or from one crate of food supplies or of ore in the pattern buffer. A guest gets the food in stock that does the most for its race (the sum of `MOOD_INC_USE_VENDING_MACHINE_CHEAP`, plain, `_EXPENSIVE`) and pays when it has it. The two gauges show the stock of food from crates. Assumed: an empty machine is not visited (in the original the guest shakes its head), it fills only while it has power, and a switch that is on glows in the colour the exe gives it. The samples the original names for the switches (`SFX_panel_dinomat_food1on` and so on) have no files.

**Faulty rooms** (`World::draw_fault`, exe `0x46F860`, saved): every 600 to 1623 rounds a working room draws whether it is faulty. Below `ROOM_DAMAGE_CUTOFF` percent of the wear (50 in the exe, no mission file names it) it never is, above that with half the wear in 32768, so 50 % at the cutoff and nearly always when worn out. A room that does not work is not faulty and looks again every 20 rounds. A repair ends the fault only with the next draw. Guests of a faulty bar get its `_FAULTY` row, a meal from a faulty dine-o-mat adds `MOOD_INC_FOOD_POISONING` (exe `0x47DF30`). Shops do not use the flag: `MOOD_INC_SHOPPING_FAULTY` belongs to a shop at the full 65535 of wear (exe `0x476F60`), which gets no energy here and so serves nobody. The faults have a generator of their own, the original draws from its common one.

**Price of a room** (`World::visit_price`, saved with the room): at first `ROOM_ENERGY_USE_COST_*` of its type (the sick bay's 200 is named by no file). An arrow moves it by 1, by 2 above 50, by 5 above 100 and by 10 above 200 (exe `0x557BA0`), between 0 and `ROOM_ENERGY_MAXIMUM_MULTIPLIER` (2) times that first price (exe `0x556E80`); the field shows five digits (exe `0x641940`). A visitor pays what is set when it goes in, in a shop when it leaves, and who cannot pay goes home. Nobody pays at a port: its panel has the field, but no routine of the port calls the payment (`0x426810`). With a price other than the first one, paying also changes the visitor's mood: `MOOD_COSTS_DOUBLE` or, below it, `MOOD_COSTS_ZERO`, each times how far the price is off (1 at double and at free), then the tip is counted from that mood (exe `0x426810`).

The price also counts when a visitor picks a place, see [What a peep does next](#what-a-peep-does-next): times 1 at the first price, `ROOM_SCORE_COST_DOUBLE` (0.7) at double and `ROOM_SCORE_COST_ZERO` (1.4) for free, linear in between, and what paying does to its mood belongs to what it expects of the room. A resident ignores the price. Not built: an arrow that is held down.

**Demolish** (`World::demolish`, exe `0x523750`):

| Room | What comes back |
| --- | --- |
| finished, wear up to `ROOM_DETERIORATION_START` | the room's hardplan crate and a furniture crate for every piece |
| building site from a crate | the hardplan crate; the pieces' `RecycleValue` straight into the store |
| building site from the build menu | `RecycleValue` of room and pieces straight into the store |
| damaged | no crates; `RecycleValue` of room and pieces; a finished one goes off in an explosion |

Every door adds the room's `RecycleValue` once more (price category 8 in the exe). What a finished room gives in energy lies on its floor as pieces of rubbish (number of pieces: fittings / 4 + 5) that the scuzzers take to the recycler. Who was on the way to the room or in it lets go and stands there, prisoners of a brig included. Differences: the pieces of rubbish are counted from the fittings instead of the occupied cells, and the factory's orders and what lies in a recycler or on a shop's shelves is lost (assumption). A furniture crate goes into a room like a beamed piece.

**Bulkhead button, single pieces** (recordings of tutorial 2 and manual): a right click on a closed bulkhead the script has offered brings up the large button (`door icons/32unlock`), a left click on it buys that deck of the segment. The button (`door icons/32unlock price`) shows the price, the mission's `SEGMENT_FROM_SCRATCH_COST` (10000 unless it names another: 0 in missions 1 to 3, 20000 in folder 05, 15000 in 06, 5000 in 08), red while the stored energy is short; the click then takes it, or only says what is missing (exe `0x4FB3A0`, `0x56A100`, `0x569E10`). Every bulkhead is bought deck by deck, each for that price; with `SEGMENT_MUST_OWN_ALL` (no mission sets it) a player advances from a segment only once it has all of its decks that the script allows (exe `0x4FAF20`). On the bio deck whatever is drawn nearest under the pointer takes the click, the door's leaves and lock panels, the land or a plant (exe `0x6A7DF0`, `0x5EA320`), so a plant before a door is marked for harvest (`StationPlay::bio_door_at`). Assumption: before a door a plant is hit within a quarter of its height around its middle line, the original goes by its leaves. A bench or a lamp comes straight out of a `furniture_plan_crate`, also onto the engineering deck: the first click lays its blueprint, the second sets it up at once, without a scuzzer. Not built: bench and lamp cannot be turned by dragging, and the build menu offers them on the entertainment deck only (assumption).

| Regel | Beleg |
| --- | --- |
| Koje 500 (`CostToBuyFurniture`), Tür 500 (`CostToAddDoor` des Raums), Unterhalt 50 je Feld | Klassendaten |
| Mindestens eine Tür und eine Koje, Türen an einer Wand | Tutorial des Originals |
| Eine Koje belegt zwei Felder: Kapsel und davor die Rampe | Boden im Modell, vermutet |
| Auch die erste Tür kostet; eine entfernte Koje bringt `RecycleValue`, eine entfernte Tür nichts | vermutet |

Die Koje wird Feld für Feld aus den Teilen des Modells gesetzt: `floor` je Feld (liegt 64 unter dem Stationsboden), `wall in` und `wall out` je Außenkante, `corner` an den vier Ecken, an einer Türkante stattdessen `doorframe`, `door left`, `door right`; je Koje `bunk base` samt Rampe, `bunk pod`, `bunk door`, `bunk inner`. Die Teilenamen sucht auch die Exe (`0x615910`). Nicht gebaut: Erreichbarkeit der Stücke von der Tür aus, laufende Kosten der Möbel.

**Kisten und Musterspeicher:** zehn Plätze. Ein Klick auf eine Kiste beamt sie hinein, ein gewählter Platz und ein Klick auf ein freies Feld setzt sie ab. Auspacken lassen sich `hard_plan_crate` und `scutter_crate`: beim Plan liegt die Blaupause mittig unter dem Zeiger, blau auf gültigem, rot auf ungültigem Grund, der Klick legt sie ab, Accept setzt den Raum ohne Kosten als Baustelle und verbraucht die Kiste, Abbrechen (Knopf oder rechte Maustaste) kostet nichts. Aus der Scuzzerkiste steigt auf dem gewählten freien Feld ein Scuzzer. Die Zähler (`port_count`, `vendor_count` usw. der Missionsskripte) liefert `World::count`, sie zählen nur fertige Räume.

Jede Kiste ist dasselbe Modell mit dem Bild ihres Inhalts aus `data/Cargo/cargo types` (Exe `0x635A70`). Die rechte Maustaste auf einer Kiste öffnet ihr Fenster, der Klick auf das Bild darin packt sie aus.

### Beaming

`world/beam.cpp`. Not only crates go into the pattern buffer: a click beams up scuzzers, furniture and the dead as well, a click on the floor puts them down again. There they are a `PortablePlacement` of the types `kBeamedScuzzer`, `kBeamedPiece` and `kDeadBody`; a body on the floor is one, too.

| Rule | Source |
| --- | --- |
| Every object says itself whether it can be beamed up. Living peeps never can, a body can once its death has been played | exe, virtual slot `0x70`: `0x4328F0`, `0x426320`; the guide on the disc: only what is not sentient |
| Beaming costs no energy, up or down | exe `0x4D65E0`, `0x4D6B90` |
| A scuzzer always can. It gives up its job, the crate it carries stays behind and somebody else brings it to where it was to go | exe `0x442940`, `0x4424A0`; that the order goes on is assumed |
| Put down it has at least `SCUZZER_BEAMING_GIVES_THEM_CHARGE` (50 of 10000) in its battery | exe `0x4D6B90` |
| Furniture can while nobody uses it, doors cannot. It goes into any room of free size it belongs in and fits into; what hangs on a wall turns to it | exe `0x414CC0`, `0x473140` |
| The last bunk or the last health charts can go as well: the room then has no place until there is a new one | assumed |
| Who dies falls (take `0x55`, `diefromhunger`) and lies there until one round in 2048, by its number, the body bursts | exe `0x426320`, `0x40E660` |
| Bodies are in nobody's way, but no room is built over them. Who dies inside a room lies in front of it | assumed |
| `scutter_count` includes the scuzzers in the pattern buffer | assumed |

**Furniture standing free** (`World::beam_free`, `can_stand`): bench, lamp and litter bin are single pieces in the original and are rooms of their own here (`room_is_furniture`). A click on one beams it up as a `kBeamedPiece` with its type as content and takes the room out of `rooms_`; the rooms behind it move up, so the indices peeps (`target`, `bin`), scuzzers and recycler arms hold are moved with them (`erase_room`). It stays while a peep is on its way to it or a scuzzer has it as its job. Put down it needs nothing but free floor cells, no outline of its own and no distance from walls, as the original checks only the cells and its navigation map (`0x473140`, `0x413900`). Out of the buffer it is blue or red over the cells the pointer is on, centred like any blueprint of fixed size.

| Rule | Source |
| --- | --- |
| A click that cannot beam something up (a door, a piece in use, a body still dying) shows `Cannotbeamup` in the line at the bottom and plays `general/cannotbeamup.TFA`; a full buffer gives `Patternbufferfull` and its voice, `Hand::refuse`, `MissionPanel::say` | exe `0x4D65E0` (text ids `0x9B32C8`, `0x9B32CC`), `0x508FB0`, `0x539EA0` |
| What is in a litter bin goes with it | assumed |
| The clock and the image projector hang on walls and stay in rooms | assumed: the engine has no wall free of a room for them |

Not built: the beams themselves and their sounds.

**Spätere Bauplankisten:** Mission 1 legt die Pläne für Lavotron, Dine-o-Mat und Recharger erst nach Zielen ab. Ohne Skript-VM sammelt `load_mission` den ersten solchen Befehl je Raumart, und nach jedem fertig gebauten Raum fällt die nächste bekannte Kiste in die Station, nach der Koje erst ab fünf Schlafplätzen (`berth_count > 0`, `bunk_count > 4` im Skript).

**Zeigen:** `pick` schneidet den Sehstrahl durch den Bildpunkt mit dem Zylinder des Bodens (oder einer Höhe darüber) und liefert Gitterkoordinaten. Wie die Blaupause aussieht, steht im nächsten Absatz. Die Leiste mit den zehn Plätzen erscheint, sobald etwas im Speicher ist, und ist eine eigene, einfache Fläche, noch nicht die Oberfläche des Spiels.

**Aussehen der Blaupause** (`StationScene::draw_ghost`, was gezeigt wird, sagt `Ghost::look`):

| Teil | Beleg |
| --- | --- |
| Bogen 10 Einheiten über dem Boden (`BLUEPRINT_HEIGHT`), Bild `data/blueprint/blueprint01` bis `04` nach der Nummer der Raumart; fester Grundriss: einmal über die Fläche und mit dem Raum gedreht, freier Grundriss: alle 6 Felder wiederholt | Exe `0x5BD470` |
| Passt der Plan nicht, ist der Bogen dunkelrot, verbotene Felder schwellen in 32 Runden auf und ab | Exe `0x5BD470` |
| Modell in zwei Durchgängen: erst grau und durchsichtig, auf 0,88 verkleinert und zum Auge gezogen, mit Tiefe; dann dasselbe Modell in Blau oder Rot, von dem nur der Umriss übrig bleibt | Exe `0x5BD0B0` |
| Rand von einem Feld um den Plan, blau oder rot, bis Accept | Exe `0x614710`; Farben aus dem Video gemessen |
| Gewähltes Möbelstück als blaues oder rotes Modell über seinen Feldern | Video |
| Helligkeit der Flächen; die beim Einrichten gesetzten Möbel stehen in ihren eigenen Bildern auf dem Bogen | nach Augenmaß; Video |
| Pfeile (`data/arrows/arrows.SSM`, ohne eigenes Bild) an den Seiten eines freien Grundrisses, die dem Zeiger folgen: beim Aufziehen und Ziehen die gezogenen Seiten, beim Tragen alle vier; je ein halbes Feld außerhalb, 128 Einheiten hoch | Exe `0x6141A0`; welche Seiten: `0x522110` und `0x5206C0` |
| Am gewählten Möbelstück je Benutzungsplatz ein Kegel mit `glow.tga` (unten 128, oben 64, 64 hoch, blau oder rot), darüber in 32 Höhe ein Pfeil, der zeigt, wie es benutzt wird; dreht mit dem Möbel | Exe `0x5D8640`; Plätze aus der Formtabelle, `0x412CF0` |
| Farbe der Pfeile: ein Braungelb, die Seitenflächen dunkler | an Bildern des Originals gemessen, die Beleuchtung der Exe ist nicht nachgesehen |

Für den ersten Durchgang schreibt ein durchsichtiges Dreieck mit `Triangle::deep` trotzdem seine Tiefe. Welche Felder verboten sind, sagt `World::blocked_cells`.

## What a peep does next

`world/choice.cpp`. A visitor or resident with nothing to do scores every room that does something for its needs, and the bio deck, then draws one (exe `0x4272A0`, rooms `0x433300`, expected gain `0x433A00`).

**Gain.** What the room does for each need (its row in the moods file) times the uses to be expected, and for a visitor what the price does to the mood. Only what rises counts, up to a full need. Every limit this gets a need over is worth 3000 more: `CUTOFF_HORNY`, `_UNDERNOURISHED`, `_TIRED`, `_DEPRESSION`, `_BORED`, `_LEAVE`, `_ILLNESS`, `_DIE`, `_CORRUPTION`, `_PSYCHOTIC`, `_BURSTING`, `_MUSTGO`; the moods files name the need each one tests. The uses are `ROOM_AVERAGE_USE_COUNT_<type>` (1 if nothing names it), in a bed as many as it takes to have slept. A dine-o-mat counts with the food in stock the race likes most, the temple with the blessing. Below `PEEP_USE_ROOM_SCORE_NEEDED_PURE` (3000 in the files) a room is out.

**Score.** The gain times

| Factor | Value | When |
| --- | --- | --- |
| `ROOM_SCORE_SCALE_PER_SQUARE` | 0.99 | per square as the crow flies: the longer side and half the shorter one. Another deck adds `ROOM_SCORE_DISTANCE_FOR_CHANGE_DECK`, which no file sets and the exe has at 0 |
| `ROOM_SCORE_BUILT`, `ROOM_SCORE_POWERED` | 3, 2 | the room stands and runs |
| `ROOM_SCORE_HAS_SPACE` | 2 | the peep is within some six cells of it and sees a free place |
| the price | 0.7 to 1.4 | visitors only |

It has to be above `PEEP_USE_ROOM_SCORE_NEEDED` (10000 in the files). [The bio deck](biodeck.md#visits-to-the-bio-deck) has a score of its own.

**Draw.** By weight, the best first. The exe draws only fifteen bits while most scores lie above 32768, so the best one nearly always wins; a second one only has a chance where the best is lower than that. With nothing to draw the peep works, chats or strolls. Work that can wait ends as soon as something could be drawn (`0x427AF0`).

Different from the original:

- There a full room turns guests away and scores `ROOM_PRESSURE_PENALTY` (0.3) for `ROOM_PRESSURE_PERSISTENCE` seconds. Here guests queue: a full room scores 0.3 times as much, so only those with a pressing need line up, and once more for every time all its places are taken, so the shorter queue is preferred.
- There somebody may walk to a room without power for nothing, and one that cannot be reached is replaced by the next in the list. Here only rooms that run and can be reached are scored.
- The factor for the rooms of an enemy (`ROOM_SCORE_ENEMYS`) is not built. A sick bay and the work in a love nest are chosen apart from the draw.

## Handel und Fabrik

**Händler** (`world/mission_run`): `trader <datei.csv>` zieht für jede Ware den Verkaufs- und den Ankaufsprozentsatz aus den Spannen der Datei und zählt `price adjust` zu beiden (Exe `0x57BDC0`). Der Preis ist der Listenpreis mal diesem Prozentsatz; Waren haben die Listenpreise `CARGO_BASIC_RRP_0001` bis `0008` in der Reihenfolge der Frachttypen der Exe (Industrie, Medizin, Nahrung, Hardware, Technik, Luxus, Erz, Schwarzmarkt). Wie viele Stück er verkauft und ankauft, sind zwei eigene Zahlen, verteilt nach je einer Spalte; was er ankauft, dann mindestens fünf je Ware. Arona handelt jederzeit, jeder andere nur bei fertigem Star Dock und einem eingestellten Targ am Comsensor; sonst dreht er ab, und eine Zeile (`Trade.txt`, `ShipDetected`) sagt, dass ein Schiff in der Nähe war (Exe `0x57E1F0`). Dasselbe gilt, wenn Dock oder Comsensor wegfallen, solange sein Ruf noch offen ist (`0x57DC10`). Die Händler würfeln mit eigenen Würfeln, damit eine längere Warenliste nichts am `rnd` des Skripts verschiebt. Während ein Händlerschiff da ist, liegt ein Frachter im Dock (Meshes `carrier` und `cargopod` aus `data/DryDock/ships.SSM`, die Lage vermutet).

**Fabrik** (`World::produce`): bis zu neun Aufträge (Exe `0x47F460`), bezahlt bei der Bestellung mit `CARGO_BUILD_GENERIC_PERCENT`, `_SCUTTER_PERCENT` oder `_HARDPLAN_PERCENT` des Listenpreises; der letzte Auftrag lässt sich gegen volle Erstattung zurücknehmen. Bis zu vier eingestellte Salthogs arbeiten daran, die fertige Kiste steht neben der Maschine. Vermutet: die Arbeit je Kiste (`CARGO_BUILD_ENERGY_TO_LABOUR` Prozent des Preises, je Salthog Talent + 1 in der Sekunde) und die Liste der herstellbaren Dinge (Waren, Scuzzer, Pläne der baubaren Räume). Das Fenster der Fabrik ist eine eigene, einfache Liste.

Gekauftes geht in einen Frachtraum mit freiem Platz, sonst auf den Boden (Exe `0x405260`). Verkauft wird aus dem Musterspeicher, vom Boden, dann aus dem Frachtraum (Reihenfolge angenommen).

## Cargo hold

`world/cargo`. Its dice are the world's own (`World::decay_`), so that nothing else shifts when something spoils.

| Rule | Source |
| --- | --- |
| Every crate but junk and damaged goods spoils. Its clock runs from `CARGO_ROT_TIMER` seconds plus 0 to 31 after it came up, then every `CARGO_ROT_TIMER` seconds | exe `0x4061B0`, `0x406630`; defaults 10 s and 0.02, `missions/00` has 5 s and 0.01, mission 3 has 10 s |
| On the floor it rots by `CARGO_ROT_RATE` each time, in a hold it recovers by twice that, in the pattern buffer and in a scuzzer's arms nothing happens | exe `0x406730` |
| At 1 it becomes a crate of damaged goods in the same place, worth `DAMAGED_GOODS_RECYCLE_PERCENTAGE` of what it would have brought in the recycler | exe `0x409070` |
| From a half on the mould shows: `degen_trashed.tga` over the picture of the crate | exe `0x635C70`; the strength in eighths is ours |
| The hold is a room of 4 x 5 cells, not of free size. It has to stand at one of the two long walls of the hull with its back to it (`room_at_wall`) | exe `0x46D520`, flag 8 |
| It has 36 places in six rows of shelves | exe `0x576BE0`, `CARGO_*` in the tuning |
| Scuzzers stow what has stood on the floor for 180 rounds and nobody wants elsewhere (`Scuzzer::Job::kStow`). At the cell beside the barrier one waits for it to open (40 of 2048 units a round up to 540), drives 384 units in, puts the crate down and backs out | exe `0x440940`, `0x441AA0`, `0x43F2F0` |
| With no hold on its own deck a scuzzer stows in one on another deck and takes the lift with the crate. Things on another deck stand far behind everything on its own in the choice. A scuzzer low on battery on a deck without a charger rides to one (the ride for it assumed) | exe `0x43F2F0`, `0x4409D0`, `World::stow_hold`, `charger_elsewhere` |
| A click on the hold, left or right, opens its window (the tutorial's "findroom cargo_bay" is the right one) with five kinds to choose from: hardplans, equipment (furniture and its plans), technology, droids and basic cargo, each with its number. A kind lists what lies there of it, a click on a row beams one into the pattern buffer. A crate from the buffer dropped onto the hold goes in | recordings of tutorial 3 |
| A crate that comes in gets a free place picked by chance and lies waiting. The droid fetches the one a scuzzer has just put down, else looks at one place a round; it flies with 22 units a step (four steps a round) and turns by a sixteenth of the way left, draws the crate in beside it and pushes it into the shelf. Without power it stands still | exe `0x5752D0`, `0x575800`, `0x576460`, `0x576640`, `0x5750F0` |
| Droid and barrier are the meshes `cargo droid` and `barrier` of `cargo.SSM`; the crate rides `CARGO_POD_OFFSET_*` in front of it, the barrier swings about `BARRIER_PIVOT_Y`/`_Z`; resting, the droid bobs by 17 units | exe `0x61C980`, `0x61C730` |
| With something from the pattern buffer in hand a click on the middle slot of the window's panel auctions it for `AUCTION_SECONDS` (40). Only other players bid; with none of them it goes back into a hold, or the buffer, and VAL says that nobody bid | exe `0x573690`, `0x573C30` |
| No flag hangs behind it | recordings of tutorial 3 |

Assumed: the row "<<" that leads back to the five kinds (the recording does not show the way back) and that the droid's picture rate in the exe is 30 a second. Missing: bidders in an auction (they come with the computer players of mission 6) and the sound of droid and barrier.

The segments (`World::span`, one run per deck): 0 is the one the mission starts with, those before it count down from -1, and so do their cells. The script's numbers go around the whole ring; `World::segment_numbered` turns them into ours the short way round. Either neighbour can be opened once `unlock` has offered it, with the button a right click on the bulkhead brings up.

A cell has one number on the ring, -128 to 127, and a segment one from -8 to 7 (`cell_on_ring`, `segment_on_ring` in `world/mission.h`); everything stored and saved has that one. Only `Span` counts on across the seam between 7 and -8, so that its end is never below its start: `Span::has` takes any number of a segment, `Span::number_of` gives the one the span uses. A difference along the ring is always `way_along` (cells) or `beside` (model units, `world/camera.h`), never a subtraction. With all sixteen segments of a deck no end is left (`Span::closed`) and the camera goes round and round.

## Scuzzers

`world/scuzzers.cpp`. Ein Scuzzer steht auf einem Feld seines Decks, geht in vier Richtungen um Räume und Kisten herum (Breitensuche über das Raster, über die Naht des Rings wie überall: durch ein offenes Schott geht es ins nächste Segment) und sucht sich Arbeit in dieser Reihenfolge, bei gleicher Art die nächste: sich laden, eine Kiste tragen, bauen, reparieren, Müll zum Recycler bringen, Müll und Leichen aufheben, einen Mülleimer leeren oder eine Kiste in den Frachtraum bringen. An einem Raum wird von den freien Feldern daneben gearbeitet, mehrere Scuzzer bauen am selben Raum.

| Regel | Beleg |
| --- | --- |
| Raum: je Grundfeld 255 Bauarbeit, ein Scuzzer leistet je Runde `SCUTTER_BUILD_RATE` (15, nur als Vorgabe in der Exe) x 4 | Exe `0x46F860`, `0x441790` |
| Baustelle in drei Dritteln der Arbeit, siehe unten | Exe `0x5BCA40` |
| Ein unfertiger Raum gibt und nimmt keine Energie und zählt nicht | vermutet |
| Abnutzung je Benutzung `FURNITURE_DETERIORATION_RATE`, repariert ab `..._FIXIT`, je Runde `..._FIX_RATE` x 4 | `build changers`, Faktor aus `0x441110` |
| Akku und Zustand `SCUTTER_BATTERY_SIZE`; je Sekunde sinkt der Akku um 2, der Zustand um 1 | Zeile `(Scutter)` unter `MOOD_INC_DEFAULT` in `moods in<NN>.txt` |
| Laden, sobald der Akku unter `SCUTTER_BATTERY_LOW` oder der Zustand unter `SCUTTER_FIXEDNESS_LOW` liegt; am Recharger `SCUTTER_CHARGE_COST` für den Akku und noch einmal für den Zustand | `build changers`, Exe `0x442220` |
| Müll sind Kisten der Art `junk` und `litter`, beide 10 E wert (`JUNK_DEFAULT_VALUE`); `junk_count` zählt beide | Exe `0x41B160`, `0x4F3F40` |
| Ein Scuzzer trägt bis zu 10 Stück (`SCUTTER_MAX_JUNK`). Ist er voll und liegt noch Müll herum, leert er sich in einen Recycler, der läuft; gibt es keinen, räumt er weiter auf und das Aufgehobene ist verloren | Exe `0x442020`, `0x440470` |
| Was der Spieler gerade abgelegt hat, rührt für `SCUZZER_LEAVE_CRATES_ALONE_TIME` (10, nur als Vorgabe in der Exe) x 6 Runden kein Scuzzer an | Exe `0x4D6B90`, `0x43F2F0` |
| Beim Leeren wird nur die Stückzahl zurückgesetzt, nicht der Wert: jede Ladung bringt die Summe aller bisherigen. Ein Fehler des Originals, übernommen | Exe `0x4423B0` |
| Durch ein Schott geht es nur zwischen den Flügeln, die Felder werden von der Mitte nach außen frei | Exe `0x4F9110` |
| Ein Feld in zwei Runden, Laden 18 Runden, Aufheben 12 Runden, Leeren 3 Runden | vermutet |
| Ein leerer Scuzzer bleibt stehen | vermutet |

Die Vorgaben der Tuning-Werte, die keine Datei nennt, stehen in der Exe an der Stelle, die den Namen anmeldet. Gezeichnet wird `data/scutter.ssm` (MkI) mit den Takes `stand`, `Walk`, `work`, `work2`, `sweep`, `throwobject`, `charge`, `boxstand`, `boxshuffle`, Müll ist je Stück ein Teil aus `data/Garbage/garbage.SSM` (Müllkisten) oder `vending garbage.SSM` (Abfall der Gäste), ausgewählt nach der Nummer (Exe `0x402EA0`). Die getragene Kiste sitzt zwischen den Händen des Modells, kleiner als am Boden; `SCUTTER_CARRY_X`, `_Y`, `_Z` (42, 225, 179) der Exe sind noch nicht gedeutet.

**Baustelle** (`StationScene::raise`, `rises`): Die Höhe, bis zu der ein Modell gebaut ist, läuft in jedem Drittel der Arbeit vom Boden zu seiner Oberkante; was in einer Grube liegt, ist von Anfang an dabei (Video: der Boden des Recyclers ist nach Sekunden Gerüst). Ob die Exe die Grube zur Höhe des Modells zählt, ist nicht geklärt.

| Teil | Beleg |
| --- | --- |
| Solange niemand gearbeitet hat: Bogen ohne Rand und darauf das Modell durchsichtig mit Umriss wie bei der Blaupause | Exe `0x614B60`, Video des zweiten Tutorials |
| Erstes Drittel: unter der Höhe das Gerüst (`data/building/3and1.tga`), darüber die Blaupause. Die Exe füllt darüber zusätzlich flach blau (`0x80000080`); im Video ist davon am wachsenden Modell nichts zu sehen, weggelassen | Exe `0x5BCA40`, Video |
| Zweites Drittel: unter der Höhe wächst das Innenleben (`internals.tga`) ins Gerüst | Exe `0x5BCA40` |
| Letztes Drittel: unter der Höhe das fertige Modell, darüber Innenleben und Gerüst | Exe `0x5BCA40` |
| Möbel eines Raums mit freiem Grundriss bleiben blau (`0x80000080`), bis der Raum steht; der Raumboden wächst auch unter ihnen | Video; der Boden darunter vermutet |

Die Höhe wird an den Dreiecken geschnitten; die Zeile des Originals, die je nach Dreieck das zweite Gerüstbild `2.tga` wählt (`0x5BCE30`), ist nicht umgesetzt.

Nicht gebaut: Scuzzer MkII und MkIII, Security Scuzzer, die Oberfläche zum Befehlen (Kisten tragen geht über `World::carry`), Abnutzung durch Benutzer und neuer Müll (kommen mit den Bewohnern, Schritt 5), andere Decks als das Technikdeck.
