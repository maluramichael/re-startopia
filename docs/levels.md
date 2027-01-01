# Missionen: was wo passiert

Stand 22.12.2026. **Skript** heißt: aus den Missionsdateien der Installation gelesen. **Berichtet** heißt: aus Spielberichten zusammengetragen und noch nicht am Spiel geprüft. Spielmechanik, Gebäude und Rassen: `docs/mechanik.md`. Lösungsweg, Fallen und Fehler des Originals je Mission: `docs/loesungsweg.md`, Quellen dazu: `docs/quellen.md`.

## Zuordnung Menü, Ordner, Text

Die Menünummer ist nicht die Ordnernummer. Skripte liegen in `missions/<Ordner>/mish<Ordner>*.txt`, Texte in `text/<Sprache>/lev<Ordner>.txt`. Einen Ordner `04` gibt es nicht.

| Menü | Ordner | Name | Sieg (Skript) | Niederlage (Skript) |
| --- | --- | --- | --- | --- |
| 1 | `01` | The Groulien Workers Party | erster Kranker geheilt | Hilfe abgelehnt, Kranker stirbt, Grundbauten doppelt verloren |
| 2 | `02` | The Grey Council | mindestens 100 geheilt bei höchstens 10 Toten | mehr als 10 Tote, dritte Verwarnung der Inspektoren |
| 3 | `03` | The Targ Collective | mindestens 100000 Energie und Kredit getilgt | Kredit offen und unter 25000 Energie |
| 4 | `11` | The Galactic Rehabilitation Authority | mindestens 100 Gefangene resozialisiert | mehr als 9 Ausbrüche oder mehr als 9 tote Gefangene |
| 5 | `12` | The Turakken Committee | 20 Entdeckungen | keine eigene Bedingung |
| 6 | `05` | The Karmarama Commune | vier ganze Segmente (das eigene und drei daneben) | Frachtauftrag verfehlt, Gegner schneller |
| 7 | `06` | The Kasvagorian Kingdom | letzter Verwalter und mehr als 5 Sektionen | allgemeine Niederlage |
| 8 | `07` | The Zedem Conclave | eigenes Aufstiegsritual zuerst | Gegner zuerst |
| 9 | `08` | The Polvakian Aristocracy | letzter Verwalter | Pacht nicht bezahlbar |
| 10 | `09` | The Siren Agency | letzter Verwalter und alle 48 Sektionen | allgemeine Niederlage |

"Sektion" ist ein Segment auf einem Deck (16 Segmente mal 3 Decks ergeben 48).

Weitere Ordner:

| Ordner | Inhalt |
| --- | --- |
| `00` | gemeinsame Skripte und Stellwerte, die Missionen per `{Datei}` einbinden (Skript) |
| `30` bis `34` | Tutorials 1 bis 5 (Skript) |
| `10` | Menüeintrag "Test Mission", Entwicklerrest (**vermutet**) |
| `90` bis `93` | nur Stellwerte, Zweck offen (**vermutet**: Schwierigkeitsstufen oder Sandbox) |
| `98` | freies Spiel (**vermutet**) |

## Freigeschaltete Decks

Die Skripte sperren Decks zu Beginn (Skript):

| Mission | Anfangs gesperrt |
| --- | --- |
| 1, 4 | Biodeck und Vergnügungsdeck |
| 2 | beide, Vergnügungsdeck wird später freigegeben |
| 3, 5 | Biodeck |
| 6 | beide, werden im Verlauf freigegeben |
| 7 bis 10 | keine Sperre |

## Ablauf je Mission

### 1: The Groulien Workers Party (Station als Rastplatz für Bergleute)

1. Port, Koje mit mindestens fünf Schlafplätzen, Lavotron, Dine-o-Mat, Recharger (Skript).
2. Auf zehn Bergleute warten, Schott zum Nachbarsegment öffnen (Skript).
3. Recycler bauen, vier Salt Hogs einstellen, Technologiekisten auspacken (Skript).
4. Mehr Personal, Einrichtungen nachziehen, zwei Comsensoren (Skript).
5. Ein kranker Diplomat kommt an. Krankenstation bauen, einen Grey als Arzt einstellen, heilen (Skript). Die Krankenstation verkauft der Händler Arona Daal (berichtet).

Weniger als zwei Scuzzer oder abgerissene Grundbauten: einmal Ersatz (berichtet).

### 2: The Grey Council (Raumspital)

- Grundbauten und Krankenstation, dann Comsensor für Krankentransporte (berichtet).
- Ablauf im Skript (4 Takte je Runde, 24 je Sekunde): Die ersten Patienten kommen 500 Takte nach Port, Krankenstation und einem Bewohner, danach sechs alle 6000 - 20 x Geheilte Takte, ab Etappe 3 acht. Etappe 2 beginnt bei genau 9 Geheilten, das Mitteldeck öffnet mit den fünf Technologiekisten dieser Etappe.
- Erster Notruf 7900 Takte nach der ersten Heilung, acht Patienten je Schiff, 15000 Energie, wenn alle acht geheilt sind (Skript). Inspektoren ab 5 Geheilten, dann alle 10100 Takte: Abfall und Ungeziefer über 4 je Sektion ist eine Verwarnung, höchstens 2 je Sektion bringt 10000 Energie (Skript).
- Patientenwellen etwa alle 250 s, ab 9 Geheilten auch Sirenen. Dazu fünf ablehnbare Sondertransporte im Abstand von 4 bis 5 Minuten: Bergbauunfall, Vergiftung, Ansteckung, explosive Krankheit, Strahlung (berichtet).
- Inspektoren kommen unangemeldet: saubere Station gibt Geld, drei Verwarnungen schließen sie (Ziel und Grenze im Skript, Schwellen berichtet).

### 3: The Targ Collective (Handelsposten)

- Grundbauten, Star Dock, Comsensor mit Targ, Handel mit vorbeifliegenden Schiffen (berichtet).
- Ziel 100000 Energie und kein offener Kredit (Skript). Recycler, Frachtraum und Fabrik helfen (berichtet).
- Die Schiffe kommen der Reihe nach (Grey, Siren, Targ, Salthog), alle 3000 Skripttakte; Arona handelt ohne Dock. Verloren ist mit offenem Kredit und unter 25000 Energie (Skript).

### 4: The Galactic Rehabilitation Authority (Gefängnis)

- Arrestzellen (Lockdown Brig) und Security Control bauen, Wachen treffen ein (Skript und berichtet).
- Sträflinge kommen über den Port. Je Resozialisierung Geld, je Flucht oder Tod Strafe (berichtet).
- Störungen: Bomben und getarnte Agenten (berichtet).
- Ordner 11. Gewonnen bei 100 Resozialisierten, verloren bei 10 Fluchten oder 10 Toten (Skript). Neue Sträflinge schickt das Skript erst, wenn es Zellen und mindestens einen Security Scuzzer gibt, und umso mehr, je mehr Zellen stehen (Skript).
- Eine Strafe dauert 400 Runden, also gut eine Minute, danach geht der Entlassene, wenn ihn niemand einstellt (Exe).
- In der Engine spielbar: 20 Zellen, 10 Security Scuzzer und 6 Wachen genügen für den Sieg nach rund 9000 Runden ohne eine Flucht.

### 5: The Turakken Committee (Forschungsstation)

- Grundbauten, Labor mit Analysator, Turakken als Forscher (Skript).
- Gegenstände kaufen und analysieren, Erforschtes in der Fabrik nachbauen und erneut analysieren (berichtet). Ziel 20 Entdeckungen (Skript).
- Störungen: Spione, Bomben, Morde (berichtet).
- Ordner 12. Die Station beginnt mit Baukisten für Collector, Port, Energieknoten, Koje, Dine-o-Mat, Lavotron und Recharger, das Labor kommt kurz danach als Technologiekiste (Skript). Gewonnen bei 20 Entdeckungen, jede gezählte bringt 10000 Energie (Skript).
- Turakken kommen, solange es mehr Laborplätze als Forscher gibt. Arona Daal handelt erst, wenn ein Projektor steht, und dann etwa alle 3000 Skripttakte (Skript). Ab der siebten Entdeckung kommen Spione (Skript).
- In der Engine spielbar: der Autopilot gewinnt mit einem Labor, fünf Werkbänken, Fabrik und Aronas Angebot nach rund 22000 Runden (etwa eine Stunde). Wie geforscht wird, steht in `engine/rooms.md`, Abschnitt Research.

### 6: The Karmarama Commune (Landwirtschaft, erster Gegner)

- Teil 1: Biodeck umformen, Karmarama einstellen, nach 100 Rotationen 50 Nahrungskisten an Arona liefern (Skript). Arona kommt erst, wenn mehr als 8 Fremde auf der Station sind (Skript, `peep_count`; dass damit alle Fremden gezählt werden, ist **vermutet**). Fehlen Kisten, ist die Mission verloren.
- Teil 2: Vor dem Gegenverwalter (Turakken, Skript) auf allen drei Decks die Sektion mit der Skriptnummer 1 besetzen, also drei Segmente neben dem eigenen öffnen (Skript). Beim Start ist davon nur das erste freigegeben, die anderen erst nach der Lieferung. 20000 Energie je Schott (Stellwert). Das Original verkauft jedes Deck einzeln (exe), die Engine alle drei zusammen. Vorher wird ein Star Dock freigegeben (berichtet).
- In der Engine spielbar: der Autopilot gewinnt mit zwei Frachtlagern an der vorderen Längswand, acht Karmarama und bemaltem Biodeck nach 9400 bis 12200 Runden.

### 7: The Kasvagorian Kingdom (Kampf)

- Als Besetzer tarnen, handeln, ausbauen, aufrüsten, dann die anderen Verwalter vertreiben (Skript: nur noch ein Spieler).
- Start zwischen zwei Besetzern, leere Segmente dazwischen, 15000 Energie je Schott (berichtet).
- Nachbarsegment sichern, Security Control, Scuzzer und Fabrik (berichtet).
- Fällt der letzte Energiesammler eines Besetzers, scheidet er aus (berichtet).
- Kein Skript startet einen Angriff: der Computer-Verwalter entscheidet selbst (`engine/fighting.md`, Abschnitt War).
- In der Engine spielbar: der Autopilot kauft bei Arona zwei Security Scuzzer, öffnet je zwei leere Segmente, erklärt den Krieg, bricht die Schotte auf und übernimmt die beiden Segmente mit den Energiesammlern, nach rund 3000 Runden. Kämpfen muss er dafür nicht: ins Nachbarsegment sieht man noch nicht, und der Computer baut dort keine Security Columns.

### 8: The Zedem Conclave (Heiligtum, Wettlauf)

1. Grundbauten (Skript).
2. Mindestens 12 Mönche einstellen und den Sterntempel in voller Größe auf dem Biodeck errichten (Skript).
3. 12 Besucher zu Büßern machen und den Tempel halten (Skript).
4. Aufstiegsritual vor dem Gegner (Skript). Ab 6 Büßern kommen Saboteure (berichtet).

- In der Engine spielbar (STP-6289). Ein Baumenü gibt es nicht, Baupläne verkaufen nur die Händler.
- Wie viele Mönche an Bord kommen, hängt an den Räumen (Skript): (Räume + 8 × Tempel + Aussichtsgalerie - Love Nests - Sammler, Booster, Recycler, Fabrik, Lavotrons, Imbisse, 2 × Gunner) / 2. Für 12 eingestellte Mönche braucht es rund zwanzig Räume.
- Der Gegner wirbt keine Besucher an: für jeden Büßer des Spielers bekommt er 5000 Energie, und bei jedem neuen Büßer stehen bei ihm ein Salt Hog und ein Targ mehr bereit (`:Fees200` in beiden Skripten). Wer Büßer sammelt und keine Mönche einstellt, verliert (im Test nach rund 38000 Runden).
- Ohne Sammler, Sammlerkiste im Puffer und Energie greift vorher die allgemeine Niederlage (`losenocollector00.txt`).
- Der Autopilot stellt jeden Mönch sofort ein, kauft bei den Händlern Baupläne für Räume, die aufs Startdeck passen, dazu Scuzzer und Security Scuzzer, und gewinnt nach 8000 bis 17000 Runden (16 Würfelfolgen).
- Arona's crate contains one memau. Once the wait expires and there is no crate left, the script can add one memau at a time until there are four (`mish07.txt`, `Memau200` and `memau300`). In the engine a memau stops after five pieces of litter. Infection and alien spawn are still missing.

### 9: The Polvakian Aristocracy (Vergnügungsstation, drei Gegner)

- Grundbauten und Technologiepläne liegen bereit (Skript).
- Regelmäßige Pacht, die mit jeder Sektion steigt. Berichtet: 3000 Energie je 10 Rotationen plus 1000 je Zusatzsegment.
- Gewinnen, indem die anderen nicht mehr zahlen können. Kampf ist nicht nötig (berichtet).
- Die Pacht rechnet das Skript selbst (`gemtimer`-Blöcke in `mish08.txt`): verloren, wenn die Energie unter der Pacht liegt (Skript).
- Die Pacht läuft in zehn Schritten ab (`gemtimer`, je 700 Takte weniger 10 je besetzter Sektion aller Spieler) und kostet 1000 je eigener Sektion. Wer sie nicht zahlen kann, verliert; ein Computergegner scheidet damit aus (`ai2.txt` bis `ai4.txt`, je 100 je Sektion alle 700 Takte).
- Gewonnen, sobald nur noch ein Verwalter übrig ist. Die Bedingung "alle 48 Sektionen" steht auskommentiert im Skript.
- `set profitspeech 1 say ...` ohne `after` gelingt im Original nicht (Exe `0x4EB110`): die Zeile schlägt fehl, keine der drei Gewinnreden erklingt. So auch hier.
- In der Engine: die Gegner kaufen die freigegebenen Segmente, überheben sich und scheiden nach 10 bis 20 Minuten aus. Der Autopilot bleibt auf einem Segment und wartet.

### 10: The Siren Agency (Endkampf)

- Grundbauten aus Kisten, dann gegen drei verbündete Verwalter die Station erobern (Skript).
- Mit dem letzten Gegner endet die Mission noch nicht: alle 48 Sektionen müssen besetzt sein (Skript und berichtet).
- Startlage: jeder ein Segment, der Spieler bei 0, die drei Gegner bei 4, 8 und 12; alle Segmente sind freigegeben (`build changers`). Die Gegner führen nur gegen den Spieler Krieg (`AI_FIGHT_*`). Sie teilen ein Skript (`mish09-2.txt`).
- Gewonnen bei `players = 1` und `segmentdecks = 48`: jedes Deck, das übrig ist, wird gekauft oder am Schott übernommen (Skript). Danach folgt der Abspann.
- In der Engine spielbar: der Autopilot wirbt Kämpfer an, erklärt den Gegnern nacheinander den Krieg und übernimmt ihre Segmente, kauft dann die restlichen Decks aus dem, was Sammler und Verkaufsräume einbringen (`peepenergy00.txt`).
- In der Engine nicht wie im Original: eine Station reicht vom eigenen Start 8 Segmente in die eine und 7 in die andere Richtung, über die Naht gegenüber wird nichts gekauft oder erobert (`World::on_grid`).

## Tutorials

| Ordner | Inhalt |
| --- | --- |
| `30` | Kamera, Puffer, Kisten auspacken, Räume platzieren |
| `31` | Geräte, skalierbare Räume, Möbel, Segment öffnen, Fremde |
| `32` | Frachtraum, Handel, Verderb |
| `33` | Biodeck: Höhe, Wasser, Feuchte, Temperatur |
| `34` | Kampf und Eroberung |

Playable are `30` to `34`. In `34` stehen acht eigene Kämpfer gegen sieben Attentäter (Spione mit Skriptrasse `spy`, per Linksklick als Ziel zu setzen), danach erklärt der Spieler den beiden Computergegnern im Management-Fenster den Krieg und erobert nacheinander ihre Segmente; wer beide Sicherheits-Scuzzer verliert, gewinnt ebenfalls. `33` läuft ganz auf dem Biodeck (`disallow decks` für die beiden anderen), seine Panels 71, 73, 76, 77 und 79 warten auf die Knöpfe der Schublade ([engine/biodeck.md](engine/biodeck.md#land-des-biodecks)). In `30` wird die Blaupause des Collectors hingelegt, wieder aufgenommen, hingelegt und mit Accept bestätigt (Panels 18, 19, 20, 22). Panel 21 sieht nur, wer schon vorher bestätigt.
