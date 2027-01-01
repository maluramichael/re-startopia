# Bio deck

## Land des Biodecks

`world/land.cpp` (`Land`) hält das Land des Biodecks und folgt dem Original (`Map::GenerateTerrain` `0x4B3890`, Pinsel ab `0x4B3150`, Fluss ab `0x4B4380`). Belegt heißt: Rechnung und Speicher des laufenden Originals stimmen überein.

**Raster.** 256 Spalten entlang des Rings (16 je Segment) mal 33 Reihen quer zur Röhre. Reihe 32 ist eine Kopie von Reihe 0, beide sind die Rumpfwände. Eine Zelle hat 8 Bytes: Höhe (int16), Temperatur, Feuchte, Wassertiefe (int16), Trübung (`min(255, Wasser * 4)`), im Original ab `0x88C1E0`.

**Erzeugung (belegt).** Aus dem Levelsamen (derselbe Würfel wie beim Boden, nach dem einen Zug des Missionsladers) in fünf Stufen von Mittelpunktverschiebung, Schritt 32, 16, 8, 4, 2. Je Quadrat gehen drei Züge an Höhe, Temperatur und Feuchte des linken Randpunkts und der Mitte, dazu bei Reihe > 0 drei an die obere Kante: das sind die 3 x 31 x 256 Züge der Tabelle bei [Boden](station.md#station-geometry). Höhenrauschen `(r - 0xFFF) * (ALT_SCALER * Halbschritt) >> 12`, Byte-Rauschen `(r - 0xFFF) * (Halbschritt * 8) >> 12`. Danach Reihe 0 nach 32, Höhe zwischen `LAND_MIN_HEIGHT` und dem Rand der Reihe (`Kante + (Mitte - Kante) * sin(pi * Reihe / 32)`, Sinus auf sechs Stellen gerundet), Wasser `max(0, -400 - Höhe)`, Temperatur und Feuchte um `Höhe / Skala` verschoben. Der Meeresspiegel -400 steht als Gleitkommazahl im Speicher des Originals und wird nirgends geschrieben. `land_like_the_original` vergleicht den Fingerabdruck aller 8448 Zellen mit dem Speicherabbild von Mission 1 (Samen `0x2A3D5`, `ALT_SCALER` 70), mit `STARTOPIA_LAND_DUMP` auch Zelle für Zelle.

**Pinsel (belegt).** Ein Befehlsbyte (`0x4B5180`): Bit 0 und 1 was (0 Land, 1 Wasser, 2 Feuchte, 3 Temperatur), Bit 2 bis 4 Größe - 1, Bit 6 glätten, Bit 7 heben. Radius `LAND_RAISE_RADIUS * Größe + LAND_RAISE_RADIUS_MIN`, Wirkung nimmt mit dem Abstand zum Quadrat ab. Eine Änderung ist ein Ziel (`0x4B3300`, höchstens 2500): Höhe ändert sich um `LAND_VIOLENCE_HEIGHT * Menge`, Temperatur und Feuchte der Zelle gehen mit `Änderung / Skala` mit. Je Runde läuft die Zelle um drei Viertel auf das Ziel zu; nach `LAND_SWELL_TIME / 4` ist sie dort.

**Wasser (teils angenommen).** Eine Zelle zieht von ihren vier Nachbarn, wenn der Unterschied von Höhe plus Wasser mindestens 2 ist, die Hälfte, kappt bei der Wasserkante der Reihe und gibt dann ihrerseits weiter (`LAND_WATER_PROCESSING` * 4 Zellen je Runde aus einer Warteschlange). Belegt ist die Reihenfolge der ersten vier Züge. `assumption:` die genaue Menge, die eine Zelle abgibt, und dass alle vier Nachbarn dazugehören. Die Prüfung ist deshalb nur: Wasser geht nicht verloren, fließt bergab und kommt zur Ruhe.

**Zahlen je Segment (belegt).** Je Segment zählt das Original die neun Klimaanteile aller trockenen Zellen zusammen, für jede Zelle mit Wasser über 50 stattdessen 255 in eine zehnte Summe, und merkt sich die höchste Zelle (`0x4B3F70`, Summen ab `0x87E8D4`, höchste ab `0x87EB54`, neu nach der Erzeugung, nach dem Laden und jede vierte Runde). `Land::segment` zählt beim Aufruf, ohne eigenen Zustand. `land_like_the_original` vergleicht vier Segmente mit dem Speicher des Originals, mit `STARTOPIA_LAND_DUMP` alle sechzehn. Gelesen werden die Zahlen im Original nur von den Besuchern des Biodecks, die sich danach ein Segment und darin ein Ziel suchen (`0x433300`, `0x4B55D0`), nicht von den Pflanzen. In der Engine: [Visits to the bio deck](#visits-to-the-bio-deck).

**Nicht gebaut.** Die Prüfung der Segmentbesitzer beim Pinsel. Die Fläche unter Gebäuden (`0x4B4710`).

**Speicherstand.** `Land::archive`, seit Version 23: Runde, alle Zellen, die Ziele und die Warteschlange.

**Ansicht.** Der Deckknopf des Biodecks zeigt dieselbe Rumpfansicht wie `-outside`, mit der Kamera in der Röhre (Grenzen wie dort, `Camera::use_bio_limits`) und dem Land darin (`Exterior::view` mit `Land`). Land haben nur gehaltene Segmente, die anderen zeigen den Hallenboden ([Exterior](station.md#exterior)). Je Zelle ein Viereck, Textur nach dem Klima aus `data/soils` (neun Böden, Reihenfolge trocken, mittel, nass mal kalt, mäßig, heiß). Das Original hält dafür eine Tabelle 9 x 64 x 64 (gebaut bei `0x5B36B0`, gelesen bei `0x5AF360`): je Schicht das Produkt einer Kurve der Feuchte mit einer der Temperatur durch 255, danach die neun Anteile einer Zelle zusammen auf 255 gebracht. `climate_scores` rechnet dasselbe und gleicht der Tabelle im Speicher Byte für Byte. Unter Wasser `soils/underwater`, die Wasserfläche mit `water.tga`.

`assumption:` Höhe und Wasser sind Rasterhöhen, eine Einheit hebt um eine Einheit (`kLandRise`). Die Zelle zeigt den stärksten Boden, die Übergänge des Originals fehlen. Beleuchtung, Wasserfarbe und die Grenze von kalt zu nicht kalt unter Wasser (Temperatur 0x60) sind geschätzt.

**Schublade (belegt).** Auf dem Biodeck kommt unter der Energieanzeige oben links eine Schublade heraus (Panel `0x52FAB0`, Bild `Interface/32osdnew5.tga`): vier Werkzeuge (Land, Wasser, Feuchte, Temperatur), das Schloss und vier Größen. Die Knöpfe heißen wie in `interface.txt` (`OSDbiodeckland` bis `OSDbiodecksize4`), ihr Klick ist `0x532EA0`: Werkzeug und Größe 0 bis 3 gehen so in das Befehlsbyte (`0x521C10`, `0x4B5050`). Am Anfang ist kein Werkzeug gewählt und die zweite Größe; das Schloss wählt das Werkzeug ab. Mit Werkzeug hebt die linke Maustaste, die rechte senkt, beide zusammen glätten, egal in welcher Reihenfolge. Eine gehaltene Taste pinselt weiter, einmal je Oberflächentakt, 24 in der Sekunde (links `0x521C10`, rechts `0x51F060`; die Tastenfunktionen ruft `0x51FC70`). Beim Glätten bleibt das Heben-Bit gesetzt (`0xC0`): Wasser kennt kein Glätten und steigt. Ohne Werkzeug markiert die rechte eine Pflanze zur Ernte (`0x5229B0`). `Interface/32bio.tga` lädt das Original und zeichnet es nie.

Lage der offenen Schublade und die hellen Bilder sind an einem Video des Tutorials 4 gemessen. `assumption:` sie springt heraus, statt zu gleiten; über der Anzeige setzt ein gehaltener Pinsel aus.

## Visits to the bio deck

`world/biodeck.cpp`. The bio deck competes with the rooms in one draw ([What a peep does next](simulation.md#what-a-peep-does-next)). Its score (`0x433300`): for every own segment the share of each climate (and of water) times the fun that climate gives the race (`MOOD_BIOROMP_*`), no more than the peep lacks, plus 3000 if that lifts its fun above `CUTOFF_BORED`. The best segment above `PEEP_USE_BIODECK_SCORE_NEEDED` (3000 in the files) goes into the draw, `BIODECK_SCORE_SCALEUP` (15) times its score. That is 45000 at the least, so who lacks much fun mostly prefers a deck it likes to a disco or a bar. The way there does not count, but there has to be one.

Whoever is drawn there rides up; one in four walks to the highest spot, the others to the best of four spots around the middle of the segment by the climate the race likes most (`0x4B55D0`; a race that likes water takes a wet one). After `PEEP_BIODECKING_HANG_TIME` rounds its needs move by the moods of that spot, each climate by its share, in water by `MOOD_BIOROMP_WATER` alone.

Residents go as well: the same routine chooses for both (`0x4272A0`), and the bio deck calls them away from their work like a room does (`0x427AF0`). Who is called to fight comes from there.

Left out: the scaling by an entry price, the engine has no price for the bio deck. Who wants no room looks at the bio deck only every five seconds, because the land of every segment is counted for it.

## Pflanzen und Ernte

`world/plants.cpp` hält die Bäume, Sträucher und Wasserpflanzen des Biodecks (im Original die Klasse `TREE`) und das Gärtnern der Karmaramas.

**Arten (belegt).** 21 Stück. Die ersten 18 sind `(Feuchteband * 3 + Temperaturband) * 2`, ein Strauch eins mehr; 18 bis 20 sind Binsen, Wasserkraut und Seerose. Die Skripte zählen sie als `tree_mtlm_count`, `bush_hthm_count` usw. (erstes Paar Temperatur, zweites Feuchte). Der Ertrag je Art steht in einer Tabelle, die `0x41B920` füllt; sie passt zur [Spielmechanik](../mechanik.md): Bäume geben zwei Kisten, der Rest eine.

**Wachsen (belegt, `0x44CD10`, `0x44D150`).** Jede vierte Runde wächst eine Pflanze um das, was ihre Stelle hergibt, dazwischen um denselben Schritt. Das Ergebnis hängt von der Stärke ihres Klimas an der Stelle ab: unter `TREE_NO_CHANGE_MIN` geht sie ein, bis `TREE_NO_CHANGE_MAX` steht sie still, darüber wächst sie, ab `TREE_PERFECT` mit `TREE_GROW_MAX`. Wasserpflanzen brauchen die passende Tiefe, alle anderen trockenen Boden. `TREE_GROW_SCALERS_0000` bis `0020` geben jeder Art ihr Tempo. Eine Pflanze wächst bis zu ihrer eigenen Größe (`1 ± TREE_SIZE_VARIATION`), die Größe ist zugleich der Maßstab ihres Modells; bei 0 ist sie weg.

**Von selbst wächst nichts.** Die Werte `TREE_SPAWN_*` liest die Exe nirgends, die Nachricht, die eine Pflanze aus dem Nichts setzt, schickt nur die Cheat-Konsole. Pflanzen kommen also allein von den Karmaramas.

**Karmaramas (Ziel `0x41C180`).** Ein angestelltes Karmarama fährt ins Biodeck, geht ein paar Zellen weit und pflanzt: zufällig eine Art, die dort wachsen würde, mit der Wahrscheinlichkeit `(Können + 1) * KARMA_PLANT_CHANCE_UNIT` in Prozent den Baum, sonst den Strauch. Die Dauer ist `(1 - Wirkungsgrad des Könnens) * 500` Runden. Ein Bedürfnis geht vor, eine Krankheit nur, wenn es eine Krankenstation gibt (`World::called_away`): sonst bräche es jede Sekunde ab und pflanzte nie. Gepflanzt wird nur auf Zellen mit geradem x und y, nicht an der Wand, ohne etwas darauf oder daneben (`0x44C7A0`). `assumption:` die Wahl des Ziels und die kürzeste Dauer von 18 Runden.

**Ernte (belegt).** Die rechte Maustaste auf einer Pflanze markiert sie (nochmal: nicht mehr). Ist eine markierte Pflanze voll, verschwindet sie und lässt ihre Kisten liegen; alle haben dazu eine Meinung (`MOOD_INC_HARVEST_PLANT`, die Karmaramas eine schlechte). Die Kisten liegen im Biodeck, ein linker Klick holt sie in den Musterpuffer, von dort kommen sie ins Lager oder zum Händler. `assumption:` die Kisten landen auf den nächsten freien Zellen.

**Ansicht.** Rumpf und Land zeichnet `Exterior`, darüber legt `StationScene` alles, was darauf steht: Pflanzen (`data/vegetation/trees.SSM` und `weeds.SSM`, je Art die Netze mit ihrem Namen, das der Wasserbinsen heißt nur `rush`), Kisten und Figuren, alle auf der Höhe des Lands (`ground_height`) und von einer Sonne beleuchtet. Welkende Pflanzen werden braun. Über einer markierten Pflanze steht ein Ring aus `data/Interface/clock` (grün: gewachsen, rot: fehlt) um die Sichel aus `32harvest.tga`. `assumption:` Größe und Höhe des Rings, die Farbe beim Welken. Der Zeiger findet eine Pflanze an Fuß oder halber Höhe, nicht an jedem Blatt.

**Schatten (belegt, `0x63B900`, `0x63B750`).** Unter jeder Pflanze ab Größe 0.01 (`SHADOW_TREE_TOO_SMALL_LIMIT`) liegt `shadowtree.tga` in Schwarz auf dem Land, so stark wie die Alpha des Bildes mal `TREE_SHADOW_COLOUR` (203 von 255). Das Quadrat ist `3 * Größe / Wert` Zellen breit, der Wert steht je Art in einer Tabelle der Exe. Das Original legt ein Netz von 3 x 3 Zellen darunter; hier werden die Dreiecke des Lands auf das Quadrat zugeschnitten. `assumption:` Die Textur wird am Rand nicht wiederholt. Ein Bild eines Mission-6-Videos (youtube EhbQ46TTTYI) zeigt den weichen dunklen Fleck unter Sträuchern und Bäumen.

**Forschung (belegt, `0x44D150`).** Jede Verbesserung der Technologie einer Art hebt ihr schnellstes Wachsen: `TREE_GROW_MAX + Verbesserungen * TREE_RESEARCH_MODIFIER`. Alle 21 Arten sind von Anfang an bekannt (`0x4C5500`). Im Spiel des Originals kommt es dazu fast nie: die Turakken verbessern Pflanzen nicht von sich aus (`0x4C5920` lässt die Nummern 50 bis 70 aus), keine Kiste lehrt eine Pflanze, und forschbar führt sie nur die Tabelle `Tech00.csv`, die der Missionen nicht. `assumption:` Im Original setzt nichts anderes die Stufe einer Pflanze.

**Keine fallenden Blätter (belegt).** `TREE_DIEFROM` liest nur die Funktion `0x60CC90`, die Blätter von einer welkenden Pflanze streuen würde. Nichts in der Exe ruft sie auf oder zeigt auf sie. Deshalb baut die Engine sie nicht; welkende Pflanzen werden braun.

**Computerspieler (belegt, `0x4CC9F0`).** Bei seinem Blick aufs Biodeck markiert er eine zufällige Pflanze ab Größe 0.15, die noch nicht markiert ist, wenn sein freies Geld höchstens `AI_TREE_CHOPPYNESS` mal deren Zahl ist, und nicht, solange mehr als 25 Kisten im Biodeck liegen. Geschnitten wird sie wie beim Spieler, wenn sie voll ist.

**Speicherstand.** Seit Version 25: die Pflanzen und ihr eigener Würfel.
