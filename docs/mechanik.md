# Spielmechanik

Stand 18.12.2026, aus Handbuch und Spielberichten in eigenen Worten. **(doppelt)** heißt von zwei unabhängigen Stellen berichtet, **(einfach)** von einer. Nichts davon ist am Spiel gemessen: vor der Umsetzung an den Dateien, der Exe oder mit dem Orakel prüfen.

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
- Bewohner (eingestellt) nutzen alles gratis und arbeiten dafür. (doppelt) Ausnahme Roulesse Wheel. (belegt: 0x4A15D0)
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
- Schädlinge: Ungeziefer frisst Müll und überträgt Krankheiten. In der Exe entsteht es aus liegendem Müll und steckt beim Plaudern an, siehe [engine/people.md](engine/people.md#contagion-and-vermin). Memaus fressen Müll, werden nach 5 Stück infektiös; aus Alien Spawn schlüpft nach etwa 200 s ein Skrasher (etwa 6 Security Scuzzer nötig). (einfach)
- Umweltereignisse: Sonneneruption (Zusatzenergie), Sternbeben (Schäden), Meteore (Comsensor warnt). (doppelt)
- Getarnte Agenten und Bomben. (doppelt) Entschärfen per Security Scuzzer (doppelt) oder im Analysator bzw. Recycler. (doppelt)

### Energie und Strom

- Energie ist Währung und Betriebsstoff. Quellen: Recycling, Rohstoffverkauf, Ausgaben der Besucher. Umwandlung Materie/Energie ist verlustbehaftet. (doppelt)
- Gespeicherte Energie = verfügbare Leistung, Punkt für Punkt, dazu das Angebot von Sammlern und Knoten: Laufkosten sind ein Budget je Runde und ziehen nichts vom Vorrat ab. (in der Exe und am Original belegt, [engine/simulation.md](engine/simulation.md#energy)) Power Booster (in den Dateien `Collector Node`) +20000 Leistung, verbraucht laufend Energie. (belegt)
- Energiesammler fasst 100000 E (belegt, in der Sandbox je Schwierigkeit 200000 oder 50000). Überschuss läuft mit höchstens 240 E je Sekunde ab. (belegt) Ein Sammler je Segment sinnvoll, maximal 1,6 Mio. (einfach)
- Bei Strommangel fallen die vom Sammler entferntesten Räume zuerst aus. (belegt)
- Booster-Verbrauch: 25 E alle 210 Runden (35 s), aus `build changers` und der Exe (belegt). Ohne Vorrat schaltet er sich ab. (belegt)

### Bauen

- Rechtsklick auf freie Fläche öffnet das Baumenü. Feste Grundrisse (Fabrik, Sammler, Dine-o-Mat) und frei skalierbare (Koje, Labor, Disco). Bei skalierbaren folgt die Möblierung. Abbruch vor Bestätigung kostet nichts. (doppelt)
- Blaupause blau = gültig, rot = ungültig. (doppelt)
- Scuzzer bauen sichtbar in drei Schritten aus der Blaupause heraus, von unten nach oben: Gerüst, Innenleben, Hülle. (belegt, Exe `0x5BCA40` und Video)
- Gebäude-Menü: Strom an/aus, einpacken, Info, Inhalt bearbeiten. (doppelt)
- Einpacken gibt Hardplan und Gerätekisten zurück, der Wert der Türen liegt als Müll da; beschädigte Räume geben nur Müll. Einen eigenen Info- oder Einpack-Knopf hat das Fenster nicht, Abriss ist Einpacken. (belegt, Exe `0x523750` und `0x54B950`; Einzelheiten in `engine/simulation.md`)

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
- Schlafen: Star Motel (5x6, 9 Gäste), Space Inn (7x8, 4), Palace Galactica (8x10, 4). Die Slugpartments sind kein Bett, siehe [Slugpartment](#slugpartment). Wer aus Koje oder Motel geworfen wird, hält es 60 Runden lang in keinem Bett aus; auf die Stimmung wirkt das nicht direkt (belegt: Exe `0x4347C0`, `0x452760`, `0x4600C0`, siehe [engine/simulation.md](engine/simulation.md)).
- Trinken und Liebe: Rough, Recreational und Cocktail Bar (ab 7x8), Love Nest (ab 5x5).
- Unterhaltung: Disco (ab 5x5), Holodrome (8x8), Oroflex (12x12), Roulesse Wheel (10x10), Viewing Gallery (9x8), Plaza Fountain (10x10, gratis).
- Läden (6x5), je mit Warenart: Music (Luxus), General (Nahrung), Computer (Hardware), Combat (Schwarzmarkt), Curiosity (Alien-Artefakte), Leisure (Luxus). Ohne Kiste wird die Ware gegen Energie repliziert. Ist der Bestand leer, kommt zuerst eine passende Kiste aus dem Musterpuffer dran, erst dann Energie (belegt: Exe `0x475E10`, `0x476080`, Kistenarten `0x475550`).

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

**Nicht nutzbar im Spiel:** Gyro und Fighting Pit nicht baubar (belegt, siehe [Gyro and Fighting Pit](#gyro-and-fighting-pit)). Ping-a-tron ohne Funktion, drei Rassen nur in den Dateien (Goma, Goulifor, Haerocan). (einfach)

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
- Ritual und Geste des Mönchs dauern 3 s; das Original wartet das Ende der Animation ab.
- Ist die Mitte belegt, nimmt die Engine den nächsten freien Platz.
- Büßer tragen im Alienfenster das Porträt eines Zedem.
- Bilder, Tempo und Takt der Feuerwolke und ihr Licht am Boden sind nach den Aufnahmen umgesetzt, nicht aus der Exe.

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
- Hinter dem Fenster steht ein festes Sternenbild; das Original lässt die Sterne unendlich weit wirken.

### Bars

| Rule | Source |
|---|---|
| Rough, Cocktail and Beer Bar: rooms 32, 33, 34, entertainment deck, free size from 6 x 6, running costs and prices of `[ROOM Rough Bar]` and so on | proven: room table of the exe, class data |
| Each has a counter and a table of one race (Spoodian, Flegicali, Hurbish): tables 3 x 3 cells, the counters of the beer and cocktail bar 5 x 5, the rough bar's 4 x 3 around a corner; four seats each | proven: shapes 0x412CF0, seats 0x450050 and 0x4517B0 |
| A guest takes any free seat. Now and then (one in 32) it goes from the counter to a table or back. It stays until body, soul, love, food, sleep or lavotron is below 3000, then pays once | proven: goal 0x450E00, 0x450CC0 |
| While seated it gets the row of `MOOD_INC_..._BAR`: fun, but it loses food. At a table a drink is `MOOD_INC_BOOZING` | proven: 0x450E00, moods file |
| With more than 1000 of drink it passes out at the table and rests (`MOOD_INC_RESTING`) until below 500 | proven: 0x450E00 |
| A faulty bar uses the `_FAULTY` row ([when a room is faulty](engine/simulation.md)) | proven: 0x450E00 |
| At the counter it drinks with the take `drink`, also where its model has a `drinkatbar` | proven: 0x450E00, 0x5B9790 |
| What a guest does at its seat lasts 12 rounds, and who has something urgent does not start for a bar | assumption |

| Looks and sound of a working bar | Source |
|---|---|
| The cocktail bar's pianist droid (`data/droids/piano.SSM`) floats about the room: a new spot every 100 rounds, off and in slowly, turned up to 45 degrees either way. It takes `turnon` and `play`, and `turnoff` and `off` when the bar stops | proven: 0x44EA00, 0x450520, 0x4503A0 |
| Where the spots are, and that a droid starts anew in the middle after loading | assumption: the original draws them from its common dice and saves the droid |
| Steam rises over the counter of the rough and the beer bar: three grey puffs a round, blown along the ring faster and faster and larger as they go, gone within 19 rounds. The cocktail bar has none, the original looks for the other two counters only | proven: 0x44F0A0, 0x608E30 |
| While the bar is faulty sparks fly from there in place of the steam: three a round, 28 rounds each, a twelfth larger every round. Born pale blue (0x7FFFFF), they go through every ninth colour of `data/flame.pal`, from white over yellow and orange to a dark red | proven: 0x44F0A0, 0x609190, 0x43C000 |
| The two leaves of the beer bar's door hang in the line of the wall, 140 units left and right of its middle and 160 high | proven: 0x627A90 |
| The picture of a puff and of a spark (`steamy.tga`), that a round is one step of it and its size the width | assumption |

Assumed: the sparks start and stop at once with the fault; the original asks for it every 25 rounds only.

Not built: the droid's spinning in a wrecked bar. How the door swings: [Room doors](#room-doors).

### Slugpartment

The fourth bar: it runs like the three others above, with these differences.

| Rule | Source |
|---|---|
| Room 25, entertainment deck, free size from 5 x 5, costs of `[ROOM Slugpartment]`; the technology `slugpartments` needs the counter, which comes with the pod | proven: room table and technology tree of the exe, class data |
| By `MOOD_INC_SLUG_BAR` it is fun for gem slugs only. It is no bed and no meal: both needs fall there. Every other race gets nothing and stays away | proven: moods file, the score of a room 0x433300 |
| The counter is a cross of five cells, its four slugs stand in the free corners and look at it. The pod is 3 x 3 cells and holds one slug, in the middle and looking out of its front | proven: shapes 0x412CF0, seats 0x4517B0 and 0x450290 |
| No steam and no sparks over the counter, also while it is faulty | proven: 0x44F0A0 looks for two other counters |
| The two leaves of the door hang in the line of the wall, 112 units left and right of its middle | proven: 0x627A90 |
| Of the takes of a seated guest the slug's model has only those for ordering, drinking and waiting at the counter; for the others it shows the first frame of its file, see [people.md](engine/people.md#takes-a-model-lacks) | proven: 0x450E00, 0x5B7490 |

Not built: the turdite a gem slug leaves behind (`data/slugpoo`). It does that anywhere on the station, not only here:

| What | State |
|---|---|
| Turdite is cargo, kind 13 of the table of goods. `turdite_count` counts it like crates; mission 8 reads it | proven: exe `0x403400`, `0x4F4370` |
| An idle slug whose mind, body and soul all lack less than `GEMSLUG_CONTENTED_POOPINESS` percent (1) drops one where it stands, with a chance of one in `GEMSLUG_ANAL_RETENTIVENESS`. It has a take of its own for that and drops it at 0.71 of it | proven: exe `0x4192F0`, `0x4BDD00`, `0x419360` |
| The engine counts turdite, but nothing makes any, so `turdite_count` reads 0 in a game | as built |

### Disco

| Rule | Source |
|---|---|
| Room 16, entertainment deck, free size from 4 x 4, nothing needed but the door; clock, teevee and lava lamp can be added | proven: room table of the exe, its flags |
| A bored guest takes a free cell, not quite in its middle, turns to another dancer (else the middle of the floor) and dances to the beat, every second one half a beat behind | proven: 0x4574F0, 0x457B60, 0x457DD0 |
| While it dances it gets `MOOD_INC_DANCING` each second, on a worn floor a mix with `MOOD_INC_DANCING_DAMAGED` by how worn it is | proven: 0x4BDE10, moods file |
| It goes when it has had its fun (`PEEP_DANCE_STOP_WHEN_FUN_MAX`) and pays then | proven: 0x457B60 |
| A record runs `DISCO_SHORTEST` rounds plus up to `DISCO_TRACK_VARY` at `DISCO_SLOWEST` beats a round or a little faster; a worn disco drags or races it (`DISCO_PITCHBEND_*`); `DISCO_DAMAGE` wears the room each round | proven: 0x457140, tuning files |
| The DJ and three lights drift through the room after the `DISCO_DJ_*` values, the walls stop them; now and then on a beat the DJ changes what it does | proven: 0x456400, 0x457140 |
| The room has a light of its own: 0.4 of grey and eight spotlights, nothing from the station's lamps. The second and the third flying light carry four each, red, green, blue and yellow, a quarter turn apart, 60 degrees off straight down. They turn with their droid, reach 3500 and are full within 0.1 and gone at 0.87 radians of opening (`DISCO_SPOT_*`, `ROOM_AMBIENT_DISCO`) | proven: 0x5F1220, 0x5F0F90 |
| The first flying light throws no light. Around it lies a picture of coloured dots like those of a mirror ball, added to everything of the room that faces it, and it turns with it. The dots are as bright as the room has power (0 to 255), below `DISCO_FADE_CUTOFF` there are none | proven: 0x60E2E0, 0x60E5A0 |
| Guests in the room and the DJ get both | the dots proven: 0x5FF4C0; the spotlights after a recording that shows dancers and DJ tinted |
| Under each of the three hang four lamps: a cone 100 long and a halo, in pale red, green, yellow and blue. They turn with the droid, its body does not. The colour of a lamp is not that of the spot below it | proven: 0x6176D0, 0x5D1400 |
| Something urgent keeps a guest away or takes it off the floor | assumption, as in the bars |

A worn record sounds slower or faster in the engine. assumption: in the exe the pitch bends only the beat, no code that hands it to the sound was found.

Not built: the DJ leans into its flight (0x6176D0, `DISCO_DJ_TILT_AMT`).

### Room doors

The doors of the rooms of free size: Berth, Sick Bay, Laboratory, Brig, Love Nest, Disco and the four bars. Every other room has a door of its own or none.

| Rule | Source |
|---|---|
| Whoever wants through a door that is not open asks for it and stands before it until it is open, on the way in and on the way out | proven: goal 0x459740, the way of a walker 0x438760 |
| It opens by `DOOR_OPEN_SPEED` x 4 a round up to `DOOR_OPEN_MAX` (7 rounds to 108), stays open for `DOOR_OPEN_TIME` / 4 rounds, the swing door of the Beer Bar for `DOOR_OPEN_TIME_SWING` / 4, and shuts as fast. Who asks while it is open keeps it open, who asks while it shuts has it open again | proven: 0x4590B0, 0x458F70, tuning files |
| Without power all doors of the room open without a sound and stay open; with the power back they shut | proven: 0x4590B0 |
| It is heard as it begins to open and as it begins to shut. Beer Bar, Slugpartment and Brig have sounds of their own, Berth, Sick Bay, Laboratory and Disco those of `facilities/generic`, the Rough Bar, the Cocktail Bar and the Love Nest none | proven: 0x458F70, 0x4590B0, the table of sounds 0x458EF0 |
| The two leaves slide apart along the wall by as much as the door is open | proven: 0x615BC0 |
| Neither leaf shows beyond the cell of the door | assumption: the original cuts the left one there, for the right one its cut has no effect |
| The leaves of Beer Bar and Slugpartment turn on hinges, away from whoever asked: 5 of 2048 a unit, 95 degrees in all. As they shut they swing through the line of the wall and back | proven: 0x627A90 |
| Rough Bar, Cocktail Bar and Love Nest have a frame but no leaves, the Brig a ramp: nothing moves there | proven: the models |
| Everybody who passes while it is open keeps it open for longer | assumption: in the original only who has waited for it |
| A door is heard as far as the HoloSuite's | assumption |

Not built: the unhappy noises of somebody who is trapped behind a door without power.

### HoloSuite

| Rule | Source |
|---|---|
| Room 18, entertainment deck, 6 x 6, researched with the technology `suites`; no hired worker | proven: room table of the exe, 0x45E740 |
| One guest at a time. A bored one has the door opened (0.4 of it a round), walks to the middle and the door shuts behind it; the others queue | proven: 0x45E740, 0x45EBC0, 0x45EE60 |
| The light builds up for 80 rounds, the show runs for 60, then the door opens (0.1 a round) and the guest leaves | proven: 0x45E7B0 |
| It gets `MOOD_INC_HOLOSUITE` once, when the show is over, and pays when it is out | proven: 0x45EE60, moods file |
| Without power the show breaks off at once, the door opens and the guest goes without paying | proven: 0x45E7B0, 0x45EE60 |
| Which film runs, that is which sound, is drawn by the race of the guest: sirens like other ones than monks | proven: 0x45EFD0, 0x784A68 |
| A guest that is beamed away or arrested ends the show, and the door shuts | assumption |

| Looks and sound | Source |
|---|---|
| While the light builds up a disc goes up and down in the dome and leaves rings behind, four beams turn, then the rings fill to discs. During the show ten screens at most float around the guest, 12 rounds each; at the end the discs go out from the top down | proven: 0x6196D0, 0x45E7B0 |
| Behind the shut door the guest is a hologram: `hologrid.tga` in shades from green to blue | proven: 0x60F740 |
| How wide the grid lies on the guest, that all of this is added to the picture, and that the door sinks into the floor | assumption |
| Sounds as the door opens and shuts, as the show starts and ends | proven: 0x45E7B0, 0x45EBC0 |
| How far away they are heard | assumption |

Not built: as the show starts the original plays the sound of the shutting door as well, here only the one of the start.

### Orophux

| Rule | Source |
|---|---|
| Room 19, entertainment deck, 10 x 10, researched with the technology `alien_artifact`; no hired worker | proven: room table of the exe |
| The creature grows once its room is built, by `OROPHUX_GROW_RATE` (0.01) a round, and serves nobody before | proven: 0x465580 |
| Eight places on a circle three cells around the middle; a guest takes the first free one from another place each round on | proven: 0x4652E0, 0x465390 |
| A guest asks to be picked up. The creature serves one wish after the other, first come first served; halfway through its take the guest is on board. Somebody who waits is idle (`MOOD_INC_IDLE`) | proven: 0x465A80, 0x466180 |
| With somebody on board and nobody waiting it undulates in one of three ways, drawn anew each time. The first time feels `MOOD_INC_OROPHUXING`, on its way to the row `_DAMAGED` as far as the room is worn; then the guest asks to be put down, pays and goes | proven: 0x465580, 0x465B20, 0x466180 |
| It rests while nobody is there | proven: 0x465580 |
| `OROPHUX_PICK_TIME` and `OROPHUX_DROP_TIME` are registered and never read | proven: no reader in the exe |
| Guests who are bored or look for love come | assumption: the original weighs every need the room raises |
| Without power nobody waits any longer, who is on board is still put down; the creature itself does not ask for power (proven) | assumption |
| A guest that is beamed away or arrested is forgotten | assumption |

| Looks and sound | Source |
|---|---|
| It is turned towards the guest it serves; between two takes the model has one that leads over, but the one back from the first undulation has a misspelt name and is not played | proven: 0x465BE0, 0x5B9790, names in `orophux.SSM` |
| From a wear of `OROPHUX_DAMAGE_DISPLAY` (10000) on it leans and circles, up to `OROPHUX_DAMAGE_MAX_AMP`, from `_MIN_FREQ` to `_MAX_FREQ` radians a round; it holds still while it reaches for somebody | proven: 0x465580, 0x626800 |
| A sound as it takes a guest and as it lets go, and a loop for each undulation that swells and fades by a tenth a round | proven: 0x466180, 0x465580 |
| The way of a guest around the circle, and how far away the sounds are heard | assumption |

### Casino

The exe calls it the Roulesse wheel (room 0x23, 9 by 8 cells).

| Rule | Source |
|---|---|
| A round of the wheel counts down from 125, one a round of the game. At 0 the pocket under the ball decides, the wheel then still makes its last small turn. The colour is called at -5, the guests learn it at -10, it is cleared at -14, and at -50 the next round starts | proven: 0x454090 |
| The ball gains 4 a round while more than 100 are left and loses 4 below 25, at most 100. The 16 pockets turn half as fast and the other way | proven: 0x454090, 0x61E020 |
| Pockets are red and green in turn. At each start some become the house's: up to a wear of a fifth `CASINO_HOUSE_WIN_COUNT` (1 in the exe, no mission file names it), above it a random number, higher with the wear | proven: 0x454090 |
| Twelve places: four at the inner desks looking at the middle, eight at the outer ones looking away from it | proven: 0x453D70, 0x453F90 |
| A guest presses its button, stakes the visit price on red or green at random, and waits for the result. Residents pay too, and mood and tip play no part | proven: 0x454C00, 0x4A15D0 |
| Who wins gets twice the price from the station and `MOOD_INC_GAMBLE_WIN`, and plays again. Who loses gets `MOOD_INC_GAMBLE_LOSE`, and the room wears by `PEEP_CASINO_DAMAGE_LOSE` (100) | proven: 0x454C00, 0x4A1770 |
| After a round a guest leaves when its fun is full or its soul is below `CUTOFF_BAD_SOUL`. A loser wants to go again in seven of eight cases | proven: 0x454C00, 0x426660 |
| At a faulty wheel everybody wins | proven: 0x454C00 |
| Without power the wheel runs down and waits at 125, the guests leave and their stake is lost | proven: 0x454090, 0x454C00 |
| Pockets and the lamps of the desks are only lit while it works, and flicker from a wear of a fifth on | proven: 0x61E020 |
| The loop of the wheel gets louder and higher with its speed | proven: 0x454090. That its pitch is the speed of playback is an assumption |
| The way of a guest through the front door and between the desks, that a loser comes back to the same casino, and how far away the sounds are heard | assumption |

### Plaza Fountain

| Rule | Source |
|---|---|
| Room 41, entertainment deck, 8 x 8, costs of `[ROOM Fountain]`; comes with the technology `plaza_lamp` or as a plan from a trader | proven: room table of the exe, class data, trader lists |
| The water has a level that rises by 8 a round up to 248 while the room works and falls by 8 when not | proven: 0x45A090 |
| Eight places, two to each quarter, on the benches between the four jets; each looks inwards along an axis. A guest takes a free one, looked for from a random one on | proven: 0x459BE0, 0x45A0D0 |
| A guest stands for one cycle of its take, sits down, sits for one cycle and 97 rounds more, to the end of the cycle, gets up and stands for one cycle | proven: 0x45A290 |
| `MOOD_INC_FOUNTAIN` comes once, at the end. Nobody pays, although the files have a price of 10 for room 41 | proven: 0x45A290 |
| It does not matter to who sits there already whether there is power | proven: 0x45A290 |
| Each jet is a dome of up to 35 nested cones over a pool, 768 units from the middle and 145 over the floor, all in `watery.tga`, added to what is behind; the pool's waves run outwards, those of the dome towards the mouth | proven: 0x624910, 0x6250F0, 0x648A20 |
| The way of a guest along the edge of the room and in at the end of a bench; for how long a gem slug, whose model cannot sit, stays there; that the room has no panel for a price | assumption |

### Gyro and Fighting Pit

Neither can be had in the original, so the engine does not have them. Every way to a room is closed for both:

| Way | What stops it | Source |
|---|---|---|
| Build menu of a deck | It lists a room only if its entry in the room table has the bit of that deck (offset 0x39, bits 0 to 2) and its technology is known. Gyro (room 20) and Fighting Pit (room 17) are the only two of the 41 rooms without any such bit. No instruction that addresses the column writes to it | proven: 0x785F48, 0x54DDB0 |
| Unpacking a plan crate | The crate window and the list of plan crates in the room panel ask for the same bit. A crate with one of the two could not be set down on any deck | proven: 0x519E30, 0x5505B0 |
| Traders | The Fighting Pit is on 178 of the 234 lists. All but four give it a share of 0 in the stock and never call it essential, and a share of 0 is never drawn; most of them would only buy one. The four that do have both in stock (`arona0002`, `trader0000` to `trader0002`) are called by no script. The compiled lists (`.ish`) say the same | proven: `missions`, 0x57BDC0 |
| Research | The game reads `Tech00.csv`, then the file of the mission. The third column says whether something can be researched; it is 0 for both in `00` and `12`, for the Fighting Pit also in `05` and `07`, and no other file names them. No technology brings one of them along or leads to it | proven: 0x4BB9A0, 0x503DD0, 0x4C5050, 0x4C58B0 |
| Mission scripts | None sets one down or teaches it, not even `researcheverything.txt` of the sandbox. Folders `07` and `12` only read `fighting_pit_count`, which stays 0 | proven: `missions` |
| Test keys of the makers | They are off in the shipped game. One makes every technology known, but the build menu still leaves both out | proven: 0x50F0C0, 0x54DDB0 |

What is left of them: sizes (Gyro 3 x 3, Fighting Pit 11 x 11), classes with their own update, `MOOD_INC_GYROING_MIN`, `MOOD_INC_GYROING_MAX`, `MOOD_INC_PITFIGHT` and the model `data/PrizeFighter`. That the model belongs to the Fighting Pit is an assumption.

### Room loops

| Rule | Source |
|---|---|
| Every room type with a `Loop.TFA` in its folder of `sfx/facilities` plays it while it works, from the middle of the room. The table is `kRoomLoops` (`app/station_sound.h`) | proven: 0x628060, 0x6B29B0 |
| One voice for each type, as loud as the nearest working room of it on the deck in view; none in the outside view | assumption |
| How it fades with the distance from the listener | assumption: full up to six cells, gone at sixteen |

## Sandbox, Tutorial, Mehrspieler

Siehe [mechanik-modi.md](mechanik-modi.md).
