# Spielmechanik

Stand 18.12.2026, aus Handbuch und Spielberichten in eigenen Worten. **(doppelt)** heißt von zwei unabhängigen Stellen berichtet, **(einfach)** von einer. Nichts davon ist am Spiel gemessen: vor dem Nachbau an den Dateien, der Exe oder mit dem Orakel prüfen.

## Grundlagen

### Station, Decks, Segmente

- Ringförmige Station (Torus), drei Decks per Turbolift, je Deck 16 Segmente, durch Schotten getrennt. (doppelt)
- **Technikdeck** (Engineering / Sub level): Docks, Ankunft der Besucher, Fracht, Fabriken, Forschung. (doppelt)
- **Vergnügungsdeck** (Entertainment / Pleasure): Läden, Unterhaltung, Wohnen. (doppelt)
- **Biodeck:** formbare Landschaft für Landwirtschaft und Erholung. (doppelt)
- Segmentgröße 16 x 32 Felder. (einfach)
- Segment öffnen: Rechtsklick aufs Schott, bestätigen, kostet Energie. Jedes Deck eines Segments wird einzeln gekauft, je zum vollen Preis; Besitz, Schlösser und Eroberung gelten je Deck. Ein leeres Segmentdeck gehört sofort dem Öffner, ein besetztes führt zum Kampf. (belegt, Exe `0x4FB3A0`, `0x4FAC80`)
- Schott über einem Gebäude schließen zerstört es (es bleiben Kisten und Müll). Schotten auf dem Biodeck sind halbrund. (einfach)

### Aliens

- Besucher zahlen für die Nutzung, haben begrenztes Guthaben und gehen, wenn es leer ist oder sie unzufrieden sind. Sie lassen sich nur indirekt über Gebäude steuern. (doppelt)
- Bewohner (eingestellt) nutzen alles gratis und arbeiten dafür. (doppelt) Ausnahme Roulesse Wheel. (einfach)
- Einstellen, Entlassen, Befördern per Rechtsklick. Werte: Können (Arbeitstempo), Hingabe (wie oft der Posten verlassen wird), Loyalität (bleibt in Krisen, hilft bei Verbrechern und Verteidigung). (doppelt)
- Ausbleibende Beförderung macht unzufrieden bis zur Kündigung, Überbeförderung freut. (doppelt)
- Werte 0 bis 5 Sterne, Beförderung je 3 Sterne, bis zu fünfmal. (einfach)
- Lebenslauf im Alien-Fenster kann gelogen sein. (einfach)

| Rasse | Arbeit | Kämpft | Klima |
|---|---|---|---|
| Groulien Salt Hog | Recycler und Fabrik (je bis 4) | ja | kalt, mittel |
| Grekka Targ | Comsensor (3 Plätze) | ja | kalt, trocken |
| Grey | Krankenstation (1 je Diagnoseeinheit) | ja | kalt, nass |
| Kasvagorian (Gor) | Security Control (bis 6) | ja, am stärksten | heiß, trocken |
| Dahanese Siren | Love Nest | nein | heiß, nass |
| Karmarama | Biodeck-Anbau | nein | mäßig, mittel |
| Turakken | Labor (1 je Forschungsmöbel) | nein | heiß, mittel |
| Zedem-Mönch | Sterntempel | nein | mäßig, trocken |
| Polvakian Gem Slug | keine; reich, scheidet wertvolles Turdite aus | auf der eigenen Seite, wenn zufrieden (unsicher) | mäßig, nass |

Jobs: (doppelt). Kämpfer: (doppelt). Klima, Platzzahlen: (einfach). Gem-Slug-Kampf: (einfach), passt nicht zum Handbuch (dort kämpfen nur die vier oberen Rassen).

### Bedürfnisse, Kriminalität, Krankheit

- Neun Werte: Mind, Body, Nahrung, Toilette, Liebe, Spaß, Schlaf, Soul (je 0 bis 10000, Start 10000) und Trunkenheit (ab 0). Unter 3000 kritisch. Mind 0 = verlässt die Station, Body 0 = Tod. (einfach)
- Zufriedene Aliens erzeugen passiv Energie (10000 Mind = 1 E), in Szenarien abschaltbar. (einfach)
- Tod kostet 1000 E Entschädigung. (einfach)
- Niedriges Mind oder Soul macht kriminell, je Rasse andere Delikte (z. B. Salt Hog zweigt im Recycler ab, Grey behandelt falsch). Security Scuzzer: ignorieren, warnen, verhaften, töten. Ohne Zelle wird abgeschoben. (doppelt)
- Krankheiten: Strahlung, Erkältung, Sonnenfieber, Nymphitus, Lunar Psychosis, Hyperactivitus, Darmwurm, Droop Eye, Volatile (explodiert), Blotchy Green, Weltraumpest, Alien Spawn. (einfach)
- Schädlinge: Ungeziefer frisst Müll und überträgt Krankheiten. In der Exe entsteht es aus liegendem Müll und steckt beim Plaudern an, siehe [architecture.md](architecture.md#contagion-and-vermin). Memaus fressen Müll, werden nach 5 Stück infektiös; aus Alien Spawn schlüpft nach etwa 200 s ein Skrasher (etwa 6 Security Scuzzer nötig). (einfach)
- Umweltereignisse: Sonneneruption (Zusatzenergie), Sternbeben (Schäden), Meteore (Comsensor warnt). (doppelt)
- Getarnte Agenten und Bomben. (doppelt) Entschärfen per Security Scuzzer (doppelt) oder im Analysator bzw. Recycler. (doppelt)

### Energie und Strom

- Energie ist Währung und Betriebsstoff. Quellen: Recycling, Rohstoffverkauf, Ausgaben der Besucher. Umwandlung Materie/Energie ist verlustbehaftet. (doppelt)
- Gespeicherte Energie = verfügbare Leistung, Punkt für Punkt, dazu das Angebot von Sammlern und Knoten: Laufkosten sind ein Budget je Runde und ziehen nichts vom Vorrat ab. (in der Exe und am Original belegt, [architecture.md](architecture.md#energy)) Power Booster (in den Dateien `Collector Node`) +20000 Leistung, verbraucht laufend Energie. (belegt)
- Energiesammler fasst 100000 E (belegt, in der Sandbox je Schwierigkeit 200000 oder 50000). Überschuss läuft mit höchstens 240 E je Sekunde ab. (belegt) Ein Sammler je Segment sinnvoll, maximal 1,6 Mio. (einfach)
- Bei Strommangel fallen die vom Sammler entferntesten Räume zuerst aus. (belegt)
- Booster-Verbrauch: 25 E alle 210 Runden (35 s), aus `build changers` und der Exe (belegt). Ohne Vorrat schaltet er sich ab. (belegt)

### Bauen

- Rechtsklick auf freie Fläche öffnet das Baumenü. Feste Grundrisse (Fabrik, Sammler, Dine-o-Mat) und frei skalierbare (Koje, Labor, Disco). Bei skalierbaren folgt die Möblierung. Abbruch vor Bestätigung kostet nichts. (doppelt)
- Blaupause blau = gültig, rot = ungültig. (doppelt)
- Scuzzer bauen sichtbar in drei Schritten aus der Blaupause heraus, von unten nach oben: Gerüst, Innenleben, Hülle. (belegt, Exe `0x5BCA40` und Video)
- Gebäude-Menü: Strom an/aus, einpacken, Info, Inhalt bearbeiten. (doppelt)
- Einpacken gibt Hardplan und Gerätekisten zurück, der Wert der Türen liegt als Müll da; beschädigte Räume geben nur Müll. Einen eigenen Info- oder Einpack-Knopf hat das Fenster nicht, Abriss ist Einpacken. (belegt, Exe `0x523750` und `0x54B950`; Einzelheiten in `architecture.md`)

Baupreise laut Menü-Abbildung im Handbuch (einfach):

| Bau | E | Bau | E |
|---|---|---|---|
| Port | 10000 | Fabrik | 6000 |
| Energiesammler | 50000 | Recharger | 1000 |
| Power Booster | 5000 | Dine-o-Mat | 2000 |
| Koje | 1000 | Comsensor | 5000 |
| Krankenstation | 6000 | Security Control | 10000 |
| Labor | 8000 | Lavotron | 2000 |
| Star Dock | 30000 | Recycler | 10000 |
| Frachtraum | 5000 | | |

### Gebäude je Deck

Sofern nicht anders markiert (einfach). Maße in Feldern.

**Nur Technikdeck:** Energiesammler (8x10), Port (6x6, 4 gleichzeitig), Koje (variabel, ab 5x5), Recycler (8x10, 10 E je Müllstück), Fabrik (9x12, 4 Salt Hogs, Warteschlange 9, 75 % der Baukosten, je Forschungsstufe -5 %), Frachtraum (6x6, 36 Kisten, nur an der Außenwand, max. 2 je Segment, stoppt Verfall), Comsensor (5x5), Star Dock, Labor (ab 6x5), Krankenstation (ab 5x5), Security Control (10x13), Lockdown Brig (ab 5x5).

**Technik- und Vergnügungsdeck:** Dine-o-Mat (5x5, 4 Plätze, 30 Portionen je Kiste), Lavotron (4x5), Security Column (4x4), Recharger, Power Booster.

**Vergnügungsdeck:**
- Schlafen: Star Motel (5x6, 9 Gäste), Space Inn (7x8, 4), Palace Galactica (8x10, 4), Slugpartments (ab 7x8).
- Trinken und Liebe: Rough, Recreational und Cocktail Bar (ab 7x8), Love Nest (ab 5x5).
- Unterhaltung: Disco (ab 5x5), Holodrome (8x8), Oroflex (12x12), Roulesse Wheel (10x10), Viewing Gallery (9x8), Plaza Fountain (10x10, gratis).
- Läden (6x5), je mit Warenart: Music (Luxus), General (Nahrung), Computer (Hardware), Combat (Schwarzmarkt), Curiosity (Alien-Artefakte), Leisure (Luxus). Ohne Kiste wird die Ware gegen Energie repliziert.

**Biodeck:** keine Bauten außer dem Sterntempel. Geländehöhe, Wasserstand, Feuchte und Temperatur per Pinsel (doppelt). Neun Klimazonen mit je einem Baum (2 Kisten) und Strauch (1 Kiste), dazu Wasserpflanzen. Die Tabelle unten stimmt mit der Ertragstabelle der Exe überein (belegt, `0x41B920`).

| Klima | Pflanzen (Ertrag) |
|---|---|
| kalt, trocken | Frostarian Snapper (Artefakte), Pinecale (Artefakte, Industrie) |
| kalt, mittel | Palabast (Luxus), Willonidia (Schwarzmarkt, Nahrung) |
| kalt, nass | Iciqueue (Medizin), Ashvella (Medizin, Industrie) |
| mäßig, trocken | Drickling (Nahrung), Mopani (Nahrung, Industrie) |
| mäßig, mittel | Lillith (Luxus), Elderbaran (Medizin, Industrie; auch Luxus berichtet) |
| mäßig, nass | Succulus (Schwarzmarkt), Mangotana (Nahrung, Industrie) |
| heiß, trocken | Cactoidal (Industrie), Eucalymus (Medizin, Nahrung) |
| heiß, mittel | Krans (Schwarzmarkt), Amadinka (Nahrung, Industrie) |
| heiß, nass | Bazack (Nahrung), Ebonicle (Nahrung, Luxus) |
| Wasser | Stickrush (Medizin), Lilyenta (Luxus), Weedicle (Schwarzmarkt) |

**Möbel und Deko** (einfach): Tür, Slumber Pod, Diagnoseeinheit, Dispenser, Medi Bed, Z-ray-Scanner, Wartecouch, Analysator, Werkbank, Workstation, Mikroskop, Replikator, Bartheken und -tische, Slug Pod, Love Chair, Zelle, Mülleimer, Lampen, Bank, Bildprojektor, Chronometer, Pflanzkübel. Je Rasse eine Statue, die deren Wohlbefinden hebt.

**Nicht nutzbar im Spiel** (einfach): Gyro und Fighting Pit nicht baubar, Ping-a-tron ohne Funktion, drei Rassen nur in den Dateien (Goma, Goulifor, Haerocan).

### Kisten, Puffer, Scuzzer

- Kistenarten: Hardplan (Gebäude, Aufstellen kostenlos), Gerät, Technologie (schaltet frei), Scuzzer, Material. (einfach)
- Acht Materialien: Nahrung, Medizin, Hardware, Industrie, Erze, Luxus, Alien-Artefakte, Schwarzmarktware. (einfach)
- Materialkisten verderben außerhalb eines Frachtraums zu Schrott. (doppelt)
- Pattern Buffer: Klick lagert ein, Klick auf freie Fläche setzt das Neueste ab, Ziehen wählt gezielt. (doppelt) 10 Plätze, keine Lebewesen, aber Tote, Scuzzer und Möbel. (Exe) Bomben ticken darin nicht weiter; dazu gibt es auch den gegenteiligen Bericht. (einfach)
- Scuzzer (Droiden) bauen, tragen, reparieren, putzen; MkI, MkII, MkIII mit steigender Leistung, Prioritäten und Lade-/Reparaturschwellen einstellbar. (einfach)
- Security Scuzzer: einziger bewaffneter Droide, verhaftet, entschärft, kämpft, hackt Schotten. (doppelt)
- Wert MkI 1000, MkII 2000, MkIII 3000, Security 3000 E; Herstellung 750, 1500, 2250, 2250 E. (einfach)

### Handel

- Arona Daal handelt von Anfang an direkt über den Puffer, ohne Dock. (doppelt) Er ist teuer. (doppelt)
- Andere Händler brauchen Star Dock und besetzten Comsensor. (doppelt)
- Zehn Händler: neun Rassen plus Arona. (einfach)
- Fenster: Angebot mit Stückzahl links, eigene Ware rechts, Daumen zeigen die Güte des Preises. Rückkauf ohne Verlust möglich. Händler nehmen nichts mehr, wenn Geld oder Bedarf fehlt. (einfach)

| Ware | verkauft von | gekauft von |
|---|---|---|
| Nahrung | Karmarama | Gor |
| Medizin | Grey | Sirene, Gor |
| Hardware | Turakken, Targ | Salt Hog |
| Industrie | niemand | Targ |
| Erze | Salt Hog | Karmarama |
| Luxus | Sirene | Grey, Slug, Turakken, Salt Hog |
| Artefakte | Slug | Turakken |
| Schwarzmarkt | Targ, Karmarama | Slug, Gor |

Tabelle (einfach). Zedem zahlen für alle Materialien etwas mehr. Technologiekisten kosten 150 bis 250 %. Arona hat immer mindestens eine Nahrungs- und Erzkiste, wenn man keine hat. (einfach)

- Weitere Schiffe: Touristen, Pilger (brauchen Tempel), Krankentransporte (1000 E je Patient, 10000 E für alle; für Mission 2 werden 15000 E berichtet). (einfach)

### Forschung

- Turakken im Labor. Gegenstände in den Analysator: schaltet Technologie frei (in der Fabrik herstellbar), die nächste im Baum oder verbessert eine bekannte und senkt Kosten. Ohne Gegenstand verbessern Forscher zufällig. (doppelt)
- 9 Verbesserungsstufen, je -5 % Kosten und Zeit. Leichen ergeben eine Autopsie. (einfach)

Forschungsketten (einfach):
- Nahrung: Dine-o-Mat, Rough, Recreational, Cocktail Bar, Slugpartments
- Medizin: Krankenstation, Dispenser, Medi Bed, Z-ray
- Müll: Mülleimer, Lavotron, Recycler
- Hardware: Comsensor, Labor, Workstation, Mikroskop, Replikator
- Hardware: Koje, Star Motel, Space Inn, Palace
- Hardware: Port, Star Dock, Viewing Gallery
- Industrie: Scuzzer MkI, MkII, MkIII
- MkI: Security Scuzzer, Security Control, Security Column, Lockdown Brig
- MkI: Recharger, Power Booster, Energiesammler
- MkI: Fabrik, Frachtraum
- Erze: Bank, Lampe, Plaza Fountain
- Luxus: Music, General, Computer, Combat, Curiosity, Leisure Store
- Luxus: Love Nest, Disco, Holodrome
- Artefakte: Oroflex
- Schwarzmarkt: Roulesse Wheel

### Gegner-Verwalter und Diplomatie

- KI-Verwalter in den Missionen 6 bis 10 und in Sandbox/Mehrspieler. (einfach) In Mission 8 "vor dem Gegner" (einfach).
- Übersicht: Beliebtheit der Station im Vergleich (Tortendiagramm), Stimmungswerte, Energiebilanz der letzten 10 min, Freund/Feind je Gegner. (einfach)
- Feind fällt nach längerem Frieden auf Freund zurück. (doppelt)
- Freunde mit offenen Schotten teilen Besucher und befristet Technologien (nur Baumenü, nicht Fabrik oder Forschung). (einfach)

### Kampf und Übernahme

- Es kämpfen Kasvagorians, Targ, Salt Hogs, Grey (absteigende Härte). Alle anderen und alle Besucher fliehen. (doppelt)
- Zielen: Linksklick markiert und erhöht die Priorität, Rechtsklick senkt bis zum Abbruch. Truppen verteilen sich nach Priorität. (doppelt)
- Sammelpunkte: rechte Maustaste halten; dann wie ein Ziel anklicken. (doppelt)
- Angriff: Gegner als Feind setzen, Schott rechtsklicken, "aufbrechen". Ein Security Scuzzer hackt das Schloss. (doppelt)
- Erobern: das ferne Schloss im angegriffenen Segment deaktivieren; Segment samt Bauten wechselt den Besitzer. Abwehren: eigenes Schloss reaktivieren. (einfach)
- Waffen beziehen Strom aus dem eigenen Netz, je weiter weg, desto schwächer. (doppelt)
- Beim Erobern: feindliche Droiden zerstören sich, Personal wird neutral. (doppelt)
- Nur mit dem Tuningwert `SEGMENT_MUST_OWN_ALL` (Vorgabe 0, keine Mission setzt ihn) muss man alle erlaubten Decks eines Segments halten, bevor man von dort vorrückt (belegt, Exe `0x4FAF20`). Wer alle Technikdeck-Segmente mit Sammlern verliert, scheidet aus. (einfach)
- Nichts (Waffen, Droiden, Personen) in feindliches Gebiet beamen. (einfach)

Kampfwerte (einfach):

| Rasse | Lebenspunkte | Rüstung | Tempo | Schaden normal / kritisch / Chance |
|---|---|---|---|---|
| Targ, Salt Hog | 200 | 1,5 | sehr schnell | 30-33 / 42 / 5 % |
| Grey | 200 | 1 | sehr langsam | 20-25 / 40 / 3 % |
| Kasvagorian | 300 | 2 | langsam | 40-60 / 100 / 10 % |

### Star Temple

Raum 40, nur auf dem Biodeck, 12 × 12 Felder, kostet nichts und lässt sich nicht bestellen (belegt: Exe, `[ROOM Temple]` der Class Data).

| Regel | Stand |
|---|---|
| Der erste angestellte Zedem-Mönch ohne Tempel baut ihn in der Mitte des eigenen Biodecks. Dort trifft ihn der Zorn Zedems: eine Feuerwolke in `ZEDEM_WRATH_HEIGHT` Höhe, `ZEDEM_WRATH_LIFETIME` / 4 Runden lang. Der Boden wird entwässert, auf Meereshöhe gebracht und von Pflanzen befreit, der Tempel sinkt in den letzten 128 Runden aus der Wolke | belegt: Exe `0x41E690`, `0x41F080`, `0x60D520`; Aufnahmen des Originals |
| Solange der neue Tempel sinkt, klingt `temple.TFA`, solange Steine sich bewegen `StoneLoop.TFA` | belegt: Exe `0x47B940`, `0x47B470` |
| Höchstens 12 Mönche arbeiten im Tempel | belegt: Exe `0x41E690` |
| Jeder Mönch stellt einen Stein auf, bis so viele stehen wie Mönche angestellt sind (höchstens 12); neue Steine sinken von 650 Einheiten an ihren Platz, 2 je Runde. Sind es mehr Steine als Mönche, verschwindet alle 16 Runden einer, vor dem niemand kniet | belegt: Exe `0x47B940`, `STONE_RISE`, `STONE_RATE` |
| Besucher (höchstens 4) gehen umher und beten (`MOOD_INC_TEMPLE` je Sekunde). Ein Mönch segnet einen Betenden: nach (15 + (2 − 15) × Können) × 0,75 × 2 Runden `MOOD_BLESSING` | belegt: Exe `0x41E830`, `0x47CB20` |
| Ein nicht angestellter Mönch mit Straftatwert geht, wenn es ihn zum Verbrechen treibt, in den Tempel arbeiten. Wen er segnet, der bekommt `MOOD_BLESSING_CRIMINAL`, und die Polizei wird gerufen | belegt: Exe `0x428010`, `0x41E690`, `0x47CB20`, `0x433F70`; vermutet: der Scutter holt ihn aus dem Tempel |
| Von einem Mönch mit Straftatwert wird niemand zum Büßer, auch wenn er angestellt ist | belegt: Exe `0x47CB20` |
| Danach wird er mit `NO_MIND + Mind × (MAX_MIND − NO_MIND) / 10000` Prozent zum Büßer (`PENITENT_CHANCE_*`, ohne Werte 50 und −50), solange die Station weniger als 23 Mönche hat | belegt: Exe `0x47CB20`, `0x41F320` |
| Sind 12 Büßer und 12 Steine da, kniet je einer vor einem Stein. Mit allen zwölf läuft das Ritual, die Büßer steigen drehend auf und verblassen (`STONE_FADE_AFTER`), Steine und Büßer sind weg, `num_ascensions` steigt | belegt: Exe `0x439DF0`, `0x47BFF0`, `0x47ADD0` |
| Skriptwerte: `temple_count`, `residentmonkscount` (angestellte Mönche), `penance_suit_count`, `num_ascensions` | belegt: Exe `0x4F3F50`, `0x4F5230` |
| Die Gebühr je neuem Büßer zahlt das Missionsskript | belegt: Missionsordner `07` |

Vermutet oder vereinfacht:
- Besucher und Bewohner gehen mit Soul unter `CUTOFF_BORED` in den Tempel; das Original wägt ihn mit den anderen Räumen ab (`0x433300`).
- Ritual und Geste des Mönchs dauern 3 s; das Original wartet das Ende der Animation ab.
- Ist die Mitte belegt, nimmt die Engine den nächsten freien Platz.
- Büßer tragen im Alienfenster das Porträt eines Zedem.
- Bilder, Tempo und Takt der Feuerwolke und ihr Licht am Boden sind nach den Aufnahmen nachgebaut, nicht aus der Exe.

### Viewing Gallery und Statue des Father Zeodorus

| Regel | Stand |
|---|---|
| Viewing Gallery: Raum 36, 7 × 6 Felder, nur an der Hüllenwand des Unterhaltungsdecks, Bau 10000 (`[ROOM Viewing Gallery]`) | belegt: Raumtabelle der Exe, Class Data |
| Arbeitet sie, gehen die beiden Läden vor dem Fenster auf (4 × `GALLERY_DOOR_RATE` je Runde bis `GALLERY_DOOR_MAX`), sonst schnell wieder zu (32 ×); dabei klingt `DoorMoving.TFA` | belegt: Exe `0x45AA40` |
| Sechs Plätze am Fenster. Wer kommt, sieht hinaus; `MOOD_INC_GALLERY`, sobald die Läden halb offen sind; nach 14 bis 20 Schritten zu je 8 Runden geht er und zahlt erst dann | belegt: Exe `0x45A910`, `0x45ADA0` |
| Statue: Möbel von 1 × 1 Feld aus der Kiste des Händlers, 8000 | belegt: Möbeltabelle der Exe, Class Data |
| Ebenso bestaunt: die neun Kunstwerke (Gnmerich, Kategukhat, Legacy, Matter, Mother, Planetscape, Endeavour, Furies, Uplanter), Peace Tower und Monument, jedes mit seiner Zeile `MOOD_INC_ART_*` oder `MOOD_INC_FURN_*`. Grundflächen 1 × 1, 3 × 1, 3 × 3 (Mother, Furies) und 5 × 5 (Planetscape, Monument); in Sicht ist ein Stück über sein mittleres Feld | belegt: Exe `0x4191A0`, `0x5DF160`, `0x412CF0` |
| Mission 8 zählt beide (`viewing_gallery_count`, `father_zeodorus_count`) für die Zahl der Zedem-Mönche | belegt: Missionsordner `07` |
| Wer vorbeigeht, schaut sich alle 8 Runden um (3 × 3 Felder, selten bis 11 × 11); eine Statue oder ein Kunstwerk in Sicht hält ihn mit Chance 1 zu `STATUE_UNLIKELINESS` auf. Er geht hin, sieht sie an, dann wirkt die Zeile des Stücks für sein Volk (Statue: `MOOD_INC_FURN_MONK`) | belegt: Exe `0x428550`, `0x4298F0` |

Vermutet oder vereinfacht:
- Das Original sucht nur den Rand des Quadrats ab; die Engine nimmt das ganze Quadrat.
- Ein großes Stück wird nur über sein mittleres Feld gesehen: vermutet, weil ein Möbel im Original wohl nur in der Liste eines Feldes steht.
- Die Dauer vor einem Stück ist für alle Völker gleich (30 Runden); im Original hängt sie an der Länge der Animation `agree`.
- Besucher mit Fun unter `CUTOFF_BORED` gehen hin, wie in die anderen Räume.
- Hinter dem Fenster steht ein festes Sternenbild; das Original lässt die Sterne unendlich weit wirken.

### Bars

| Rule | Source |
|---|---|
| Rough, Cocktail and Beer Bar: rooms 32, 33, 34, entertainment deck, free size from 6 x 6, running costs and prices of `[ROOM Rough Bar]` and so on | proven: room table of the exe, class data |
| Each has a counter and a table of one race (Spoodian, Flegicali, Hurbish): tables 3 x 3 cells, the counters of the beer and cocktail bar 5 x 5, the rough bar's 4 x 3 around a corner; four seats each | proven: shapes 0x412CF0, seats 0x450050 and 0x4517B0 |
| A guest takes any free seat. Now and then (one in 32) it goes from the counter to a table or back. It stays until body, soul, love, food, sleep or lavotron is below 3000, then pays once | proven: goal 0x450E00, 0x450CC0 |
| While seated it gets the row of `MOOD_INC_..._BAR`: fun, but it loses food. At a table a drink is `MOOD_INC_BOOZING` | proven: 0x450E00, moods file |
| With more than 1000 of drink it passes out at the table and rests (`MOOD_INC_RESTING`) until below 500 | proven: 0x450E00 |
| A worn out bar uses the `_FAULTY` row | assumption: from `ROOM_DETERIORATION_START` on; the original draws anew every few minutes above `ROOM_DAMAGE_CUTOFF` whether the bar is faulty |
| What a guest does at its seat lasts 12 rounds, and who has something urgent does not start for a bar | assumption |

| Looks and sound of a working bar | Source |
|---|---|
| The cocktail bar's pianist droid (`data/droids/piano.SSM`) floats about the room: a new spot every 100 rounds, off and in slowly, turned up to 45 degrees either way. It takes `turnon` and `play`, and `turnoff` and `off` when the bar stops | proven: 0x44EA00, 0x450520, 0x4503A0 |
| Where the spots are, and that a droid starts anew in the middle after loading | assumption: the original draws them from its common dice and saves the droid |
| Steam rises over the counter of the rough and the beer bar: three grey puffs a round, faster and larger as they go, gone within 16 rounds. The cocktail bar has none, the original looks for the other two counters only | proven: 0x44F0A0, 0x608E30 |
| The picture of a puff (`steamy.tga`), that a round is one step of it and its size the width | assumption |
| A working bar plays `Loop.TFA` of its folder in `sfx/facilities`, from the middle of the room | proven: 0x628060, 0x6B29B0 |
| How it fades with the distance from the listener | assumption: full up to six cells, gone at sixteen |

Not built: a worn out bar's sparks in place of the steam (0x609190), the droid's spinning in a wrecked bar, the sound of the beer bar's door (room doors do not open yet), the loops of the other rooms.

### Disco

| Rule | Source |
|---|---|
| Room 16, entertainment deck, free size from 4 x 4, nothing needed but the door; clock, teevee and lava lamp can be added | proven: room table of the exe, its flags |
| A bored guest takes a free cell, not quite in its middle, turns to another dancer (else the middle of the floor) and dances to the beat, every second one half a beat behind | proven: 0x4574F0, 0x457B60, 0x457DD0 |
| While it dances it gets `MOOD_INC_DANCING` each second, on a worn floor a mix with `MOOD_INC_DANCING_DAMAGED` by how worn it is | proven: 0x4BDE10, moods file |
| It goes when it has had its fun (`PEEP_DANCE_STOP_WHEN_FUN_MAX`) and pays then | proven: 0x457B60 |
| A record runs `DISCO_SHORTEST` rounds plus up to `DISCO_TRACK_VARY` at `DISCO_SLOWEST` beats a round or a little faster; a worn disco drags or races it (`DISCO_PITCHBEND_*`); `DISCO_DAMAGE` wears the room each round | proven: 0x457140, tuning files |
| The DJ and three lights drift through the room after the `DISCO_DJ_*` values, the walls stop them; now and then on a beat the DJ changes what it does | proven: 0x456400, 0x457140 |
| The lights throw red, green and blue spots, lean towards where their droid looks and light the glitter floor | assumption: after recordings, the drawing code is not read |
| Something urgent keeps a guest away or takes it off the floor | assumption, as in the bars |

A working disco plays `sfx/facilities/Disco/Loop.TFA` like the bars their loops (exe `0x6B29B0`).

Not built: a worn record does not sound slower or faster.

## Sandbox, Tutorial, Mehrspieler

### Sandbox

Die Sandbox ist der Missionsordner 98 (belegt, Exe `0x4BB9A0`). „Sandbox“ im Hauptmenü führt direkt auf die Seite mit den Regeln (belegt, Original im Orakel). Zeilen, Vorgaben und Werte aus der Exe (`0x4BA4F0` bis `0x4BAF91`, belegt):

| Zeile | Auswahl | Vorgabe |
| --- | --- | --- |
| Krieg zwischen Spielern | an, aus | an |
| Zeitlimit (Minuten) | 30 bis 600 in Schritten von 15 | aus, 315 |
| Sieg nach Punkten | 200000 bis 5000000 in Schritten von 100000 | aus, 2600000 |
| Sieg nach Forschung | 1 bis 65 Entdeckungen | aus, 33 |
| Sieg nach Gebiet | 4 bis 48 Segmentdecks | aus, 26 |
| Sieg nach Energie | 200000 bis 1000000 in Schritten von 50000 | aus, 600000 |
| Nötige Siegbedingungen | alle, eine, zwei, drei | alle |
| Energie | 200000, 100000, 50000 (Startenergie und Fassung je Sammler) | 100000 |
| Computerspieler | keiner bis drei | keiner |
| Forschung | langsam, mittel, schnell, sofort (Faktor 0,5, 1, 2; sofort: alles bekannt) | mittel |
| Wirtschaft, Besucher, Bewohner | leicht, mittel, schwer | mittel |
| Sonneneruptionen, Meteore, Sternbeben, Spione | nie, selten, mittel, häufig | mittel |

- Das Skript liest die Regeln als `OPT_...` und bindet damit Dateien ein: `{missions\00\EconomyEasy.txt|OPT_ECONOMY=0}`. Die Schwierigkeit lädt Dateien der Ordner 90 und 91 (Wirtschaft) und 90 bis 93 (Stimmungen von Besuchern und Bewohnern). (belegt, Spieldateien)
- Punkte: Energie + 1000 je Person + 20000 je Entdeckung und je dazugekauftem Segment. (Exe `0x4F4260`; dass nur die dazugekauften zählen, ist vermutet)
- Forschungsgeschwindigkeit: ein Arbeitsschritt im Labor zählt 0,5 (Slow), 1 (Moderate) oder 2 (Fast), abgeschnitten; bei „sofort“ ist alles bekannt und Verbesserungen zählen 1. (belegt, Exe `0x43DB70`)
- Zeitlimit: eine Minute sind 360 Runden, danach Ende mit Punktestand. (belegt, Exe `0x4ADD40`)
- Computerspieler: so viele wie gewählt, höchstens `AI_PLAYERS` (3) der Tuningwerte, mit den Skripten `mish98-2.txt` bis `mish98-4.txt`; Start in den Segmenten `PLAYER_<n>_SEGMENT` (4, 8, 12). `UNLOCK_ALL_SEGS` gibt jedem jedes Segment zum Kauf. (belegt, Exe `0x4BB9A0`, `0x4FAC80`, Spieldateien)
- Krieg aus: niemand kann Krieg erklären (`LEVELOPT_DECLARE_WAR`, Exe `0x4DDC10`). (belegt)
- `place_peep spy ... enemies` setzt in die Station jedes Kriegsgegners des Absenders einen Agenten; `enemy_count` zählt die Kriegsgegner. (belegt, Exe `0x435320`, `0x4F5170`)
- Am Ende des Zeitlimits gewinnt der höchste Punktestand (Exe `0x4F4100`); Gleichstand für den Menschen ist vermutet.

Einstellungen laut Handbuch (einfach): Anzahl KI-Spieler, Eroberung an/aus, Forschungsdauer, Startenergie, Anspruch der Besucher, Anspruch der Bewohner, Häufigkeit von Sonneneruptionen, Meteoren, Sternbeben und Spionen.

- Siegbedingungen einstellbar oder keine. (einfach) Das Handbuch listet für Sandbox keine; vermutlich per Patch ergänzt (nicht geprüft).
- Schwierigkeit Leicht, Mittel, Schwer (einfach):

| Wert | Leicht | Mittel | Schwer |
|---|---|---|---|
| Recyclingwert | = Kosten | 1/4 | 1/10 |
| Fabrik-Energieanteil bzw. Zeitfaktor | 20 % | 25 % | 50 % |
| Basiskosten | 75 % | 75 % | 85 % |
| Anheuern | -40 % | normal | x2 |
| Segment öffnen (E) | 10000 | 10000 | 15000 |
| Scuzzer laden (E) | 100 | 200 | 300 |
| Verbrecher stiehlt (E) | 10 | 100 | 500 |
| Booster je 30 s (E) | 15 | 25 | 50 |
| Portionen je Kiste (Dine-o-Mat) | 40 | 30 | 20 |

### Tutorials

| Nr. | Titel | Inhalt |
|---|---|---|
| 1 | Building and Beaming | Maus, Kamera, Puffer, Meldungen, Kisten auspacken, Räume platzieren |
| 2 | Advanced Building and Aliens | Geräte, skalierbare Räume, Möbel, Raum bearbeiten, Segment öffnen, Alien-Fenster |
| 3 | Cargo and Trading | Frachtraum, Handel mit Schiff, Verderb, Scuzzer als Träger |
| 4 | Biodeck Basics | Höhe, Wasser, Feuchte, Temperatur, Pinselgröße, Sperre |
| 5 | Combat and Conquest | Kämpfer, Sammelpunkte, Zielen, Feind setzen, Schott aufbrechen, Schloss erobern |

Titel (einfach). Inhalte (einfach).

### Mehrspieler

- LAN (TCP/IP oder IPX) und Internet über GameSpy. (doppelt)
- Bis zu 4 Spieler. (einfach) Das Handbuch nennt nur ein einstellbares Maximum für menschliche oder KI-Spieler.
- Spiel anlegen: Name, Maximalzahl, Passwort. Chat. (einfach)
- Einstellungen: KI-Ersatz für fehlende Menschen, Spielersymbol, Siege nach Energie, Segmenten, Forschung oder Punkten, dazu alle Sandbox-Regler. (einfach)
- Punkte: 1 E = 1, Entdeckung = 20000, Segment = 20000, Alien = 1000. (einfach)
- Mehrere Siegbedingungen gelten gemeinsam, alle müssen erfüllt sein. (einfach) Ob ein Patch die Anzahl der nötigen Bedingungen einstellbar macht, ist offen.
- Bündnisse, Angriffe, Spionage, Sabotage. (doppelt)
- Versteigern von Waren aus dem Frachtraum-Menü. (einfach)
