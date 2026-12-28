# The way through the missions

As of 2026-12-22, for the mission cards and the autopilot. Goals, order, traps and known bugs per mission, in our own words. Source keys: [quellen.md](quellen.md). Win and lose conditions from the scripts, folder numbers and locked decks: [levels.md](levels.md).

**How sure is a statement?**

| Mark | Meaning |
| --- | --- |
| (script) | read from the mission files, see `levels.md` |
| (A, F) | reported by at least two independent sources, named in brackets |
| (once: A) | one source only, check before building on it |

W and G share text and count as one source. "Deck" is one deck of one segment (48 in total), "segment" all three decks. Nothing here has been driven in our engine yet, except mission 1 (`mission_1_is_won`, [mission1.md](mission1.md); with a player's inputs only: [durchspielen.md](durchspielen.md)).

## What every mission shares

1. Place the energy collector first: the client's starting money often arrives only then (A, V1). Then port, power booster, recharger, berth, Dine-O-Mat, Lavatron.
2. Hire Targs for the Comsensor, Salt Hogs for recycler and factory (four each), Greys for the sick bay, Karmaramas for the bio deck.
3. A cured patient from a distress ship pays 1000 E, a fully cured ship a bonus on top (A, S2, T). 10000 E is the usual bonus (A, F, S2, T).
4. Greys pay the most for luxury goods, Sirens for medical goods. That trade carries missions 3, 6, 7 and 10 (A, F, L, V1).
5. Bombs: beam up, drop into the recycler (A, T, W). A left click with the bomb on top of the buffer puts it back on the floor (A, V1).
6. Promote residents when they ask, or they quit (A, S1, T).

## 1: The Groulien Workers Party

- **Goal:** heal the sick diplomat (script).
- **Way:** the steps in [mission1.md](mission1.md) match the reports (A, F, L, W).
- **Traps:**
  - Refusing the diplomat or treating him too slowly loses (script, W).
  - Arona sells the sick bay for 6000 E (A, W): do not spend below that.
  - A demolished basic building is replaced once, the second time loses (script, W).

## 2: The Grey Council

- **Goal:** 100 cured, at most 10 dead (script).
- **Way:**
  1. Basics, first sick bay close to the port (F, T), four diagnosis units and couches (A, L).
  2. Open the neighbouring deck, recycler with Salt Hogs, Comsensor with Targs (A, F).
  3. Second and third sick bay only when there are Greys to staff them (A, F, L).
  4. Pleasure deck after 9 cured (once: W): motel, shops, Love Nest.
  5. Accept distress ships only with free Greys (F, T).
- **Numbers:** arrivals every 250 s, five special ships 4 to 5 minutes apart starting 5 minutes after the first cure (once: W). An excellent inspection pays 10000 E, two or fewer problems per deck; more than four per deck is a warning (once: W).
- **Traps:**
  - More Greys than diagnosis units, about half as many again (once: A), or patients die during breaks (A, F).
  - Litter: bins, many Scuzzers, beam it up yourself when inspectors arrive (A, F, L).
  - Medical supplies run out (A, F).
- The bonus for a fully cured ship is 15000 E (script; W has it right, F says 10000 E).
- **Contradiction:** hire only skilled Greys (F from 3 stars, L from 2) or every Grey (A).

## 3: The Targ Collective

- **Goal:** 100000 E in store with the loan repaid (script). Cargo does not count (V1, A sells everything at the end).
- **Way:**
  1. Collector brings 50000 E (A, L, V1).
  2. Open both neighbouring decks (A, F, V1), Star Dock into a corner, Comsensor with a Targ, cargo hold.
  3. Buy medical goods from Greys, sell to Sirens; buy luxury goods from Sirens, sell to Greys (A, F, L).
  4. Disco and Love Nest from the Sirens (A, F), recycler (A, L).
  5. Near the goal: stop buying, sell everything (A, V1).
- **Other way that won:** factory with a full queue of luxury goods at about 650 E each, sold for up to 1250 E (once: V1).
- **Traps:**
  - Without power the dock is dead: keep 10000 to 15000 E (A, V1).
  - Below 10000 E Arona offers a loan, which must be repaid from at least 30000 E (once: A). The script's lose condition matches that.
  - Packing up a full cargo hold loses the cargo (once: V1).
- **Contradiction:** the factory is worth it (L, V1, W) or not (A).

## 4: The Galactic Rehabilitation Authority

- **Goal:** 100 rehabilitated, at most 9 escaped and at most 9 dead (script).
- **Way:**
  1. Port, recharger and brig right next to each other, brig door towards the port (A, L).
  2. Security Control with the Kasvagorians who arrive (A, V1).
  3. Start with 6 to 9 cells (A, L, V1), grow to about 16 (A, F).
  4. Security Scuzzers up to 10 to 15 (A, F), Security Columns at the port (F, W).
  5. Hire cured convicts as guards on their way out (A, F, V1, W).
- **Numbers:** +1000 E per rehabilitation, -2000 E per escape (A, V1, W). VAL reports progress at 20, 40, 50, 60, 75 and 90 (once: V1). The rush gets heavy from about 70 (once: A).
- **Traps:**
  - The ring over a convict turns from green to red; when it is red they leave with the next ship. Beam a Security Scuzzer next to them (F, G).
  - No free cell means no arrest (A, G).
  - Agents and bombs (A, L, V1).
- **Trick:** pack up the port while the cells are full, unpack it later (F, S1, W). The rebuild must allow this.
- **Contradiction:** open both neighbouring decks (F) or keep the third closed so convicts stay near the port (A).

## 5: The Turakken Committee

- **Goal:** 20 discoveries (script). One wiki table says 100, which is wrong.
- **Way:**
  1. Basics, lab with one analyser and up to eight workbenches (A).
  2. One crate of every material from Arona into the analyser (F, L, W).
  3. Factory with four Salt Hogs as early as possible: it builds what was discovered for the next analysis (A, L, V1, W).
  4. Love Nest and other pleasure rooms for the scientists (A, F, L, W).
  5. Two to four labs, since each takes only one analyser (V1, W).
- **Order that reached 20** (once: A): food to Dine-O-Mat, ores to bench, hardware to slumber pod, industry to factory, luxury to love chair, industry to Scuzzer Mk I, berth to Star Motel, hardware to Comsensor, Mk I to recharger, luxury to music shop, hardware to port, factory to cargo hold, bar to bar unit, Love Nest to disco, recharger to power booster, music shop to general store, medicine to sick bay, booster to collector, analyser to dispenser, Mk I to Security Scuzzer.
- **Numbers:** 10000 E per discovery (A, L, V1, W).
- **Contradiction:** one good lab is enough (L) or several small ones (V1, W).
- **Traps:**
  - An improvement of a known item does not count as a discovery (once: A).
  - Spies, bombs and murders: hire fighters, Security Scuzzers (A, F, L, W).
- **Contradiction:** the list in A gives "analyser to dispenser"; the technology chart in T has medicine to dispenser. Follow the data files.

## 6: The Karmarama Commune

**Part 1: 50 food crates in 100 rotations.**

1. Basics, then the bio deck at once, all Karmaramas hired (A, F, W).
2. Soil: fully hot and wet for Bazack (F, G, V1, W), or temperate and dry for Drickling and Mopani (A, W). VAL names the same two climates (V1).
3. At least two cargo holds (A, G, V1, W), more Scuzzers, best Mk II (A, W). A hold stands against a long wall, so keep other rooms two cells further in. One hold takes 36 crates and the pattern buffer 10, too few for 50.
4. Arona first calls once more than 8 visitors are aboard (script) and sells the second hold.
5. Arona collects when the 100 rotations are over, not at the 50th crate, and takes exactly 50 (A, V1). Crates left outside rot before that.

**Part 2: four whole segments before the Turakken opponent.**

1. The Star Dock comes as a gift. Do not buy one in part 1 although VAL suggests it (once: G).
2. Change the soil to luxury and medical plants, sell to Greys and Sirens (A, F).
3. Put all money into bulkheads, 20000 E each (A, V1). Only the first one is offered before the delivery (script).
4. A segment counts only with all three decks. V1 held more than four decks on single levels without winning and won with the last missing deck (A, V1).

- **Numbers:** one rotation is about 28 s. That follows from W (10 rotations are 4:40) and fits the rotation messages in V1.
- **Opponent:** takes further bio decks almost at once, technical decks much later. No attack seen (once: V1).
- **Traps:**
  - Meteors hit bio decks (once: V1).
  - Serve natural food in the Dine-O-Mat to keep the Karmaramas (F, T).
- **Gap:** what happens on a missed delivery is only known from the script condition, nobody shows it.

## 7: The Kasvagorian Kingdom

- **Goal:** only one player left and more than 5 decks (script).
- **Start:** between two squatters, with empty segments in between (A, S2, W). A bulkhead costs 15000 E (A, V1). VAL asks for at least ten Kasvagorians plus other fighters (S2, V1, W).
- **Way:**
  1. Basics, then Star Dock, Comsensor, sick bay and cargo hold from Arona (A, L, S1).
  2. Income from bio deck and trade, distress ships and pilgrims' money as extra (A, F, S2, S3).
  3. Security Columns at the bulkhead and next to its lock before the first breach (A, S1, S2, S3).
  4. Hire every fighter. First attack with 24 to 45, of these 12 to 25 Kasvagorians (A, F, S1).
  5. Set only one squatter to foe, breach, hold the muster point, then capture the inner lock with a Security Scuzzer from the buffer (A, S3).
  6. In the segment with the energy collector all fire on the collector (A, F, S2, V1).
  7. Recover, then the second squatter the same way, with 30 fighters or more (A).
- **End:** destroying the last collector expels a squatter; the droids shut down and the rest of the territory can be taken without a fight (S2, W). In V1 the win came right after the second squatter's only collector fell (part 4, minute 37).
- **Attacks on the player:** after 20 minutes (once: S1) or about 2 hours (once: S1). The side is that of the squatter who expands towards the player (A).
- **Traps:**
  - No Security Scuzzer left means no lock can be opened or closed (S2, T).
  - A squatter must be set to foe before the breach (A, S3). The status falls back to friend after some peace (once: T).
  - Ignoring one squatter lets that one fill the station (once: S2).
  - Captured rooms are switched off and use energy when switched on (A, S1).
- **Contradiction:** first target the squatter who expands towards you (A), or build your rear on the side of the slower one (S2). Both can hold at once.
- **Contradiction:** lab and factory needed for Security Scuzzers (L, S2) or a waste (S1).

## 8: The Zedem Conclave

- **Goal:** own ascension ritual before the opponent (script).
- **Way:**
  1. Basics. Two monks arrive and start the temple on the bio deck (A, V1, V2).
  2. Hire every monk. Each adds one stone, full size needs 12 (A, L, V1, V2, W).
  3. More rooms attract more visitors and monks (A, W): motel, bar, shop, Viewing Gallery.
  4. Comsensor for pilgrim ships (G, V1, V2).
  5. 12 penitents while the 12 monks stay. The ritual then starts by itself (A, G, V1).
- **Numbers:** 5000 E per penitent (A, G, V1, V2). First penitent at minute 17 to 18, win at minute 34 of the video (V1, V2). Monk limit: one per two rooms, never below four; Viewing Gallery and the Father Zeodorus statue count double, Security Columns count against it (once: W).
- **End:** VAL announces the ritual, the penitents rise and vanish, the stones go, then the win (V1, W).
- **Opponent:** sits on the far side, visible through the bio deck window (A, V2). VAL reports their count. In V1 the opponent had 12 penitents first and still lost, probably for lack of monks (assumption).
- **Traps:**
  - No Love Nest, it keeps monks away (A, W).
  - Saboteurs from the 6th penitent on (once: W); agents reported late by A, V1 and V2 too.
  - Criminal monks curse instead of bless, so keep Security Scuzzers and a small brig (A, R).
- **Contradiction:** starting energy 100000 (V1) or 400000 (V2), both from captions. Read the script.
- **Script:** the assassins come every `20000 - 300 × penitents` turns and the saboteurs every `30000 - 300 × penitents`. From 67 penitents on the first interval is negative and an assassin arrives at every script step, thousands of them within minutes. Only somebody who keeps converting and does not hire 12 monks gets there. One agent in six looks like a Zedem monk, so it shows as monks piling up, while the visiting monks stay within their limit. The original has the same arithmetic: it runs every block of the script on each update (`0x4F19B0`) and queues these arrivals at the port (`0x4375B0`), with no limit on agents found. So it is left as it is. The port of the original lets the queue in at its own pace (not measured), here they appear at once. Read from the executable, not observed in the running original.

## 9: The Polvakian Aristocracy

- **Goal:** last administrator (script; a condition for all 48 decks is commented out there). Losing: the rent cannot be paid (script). No violence between administrators (V2, V3, W).
- **Start:** the client provides collector, port, booster, Star Motel, Space Inn, Love Nest, Dine-O-Mat, Lavatron, recharger, Comsensor (W; most of them also A, V2). No berth (V2, V3).
- **Rent:** 1000 E per occupied deck every 10 rotations, so 3000 E at the start (A, V1, W).
- **Way:**
  1. Stay small: 3 to 6 decks until only one opponent is left (A, G, L, V1).
  2. Sick bay and distress ships, tourist parties, disco, shops, bar (A, G).
  3. Three Security Scuzzers or more, a column at the port, bins and a recycler (A).
  4. Check the rotation counter before buying anything (G).
- **Opponents:** they overexpand and drop out one by one. The first two went at minute 11 and 26 (V2) and 23 and 41 (V3). The third takes by far the longest: V3 won at minute 130.
- **Traps:**
  - Star Dock: no room and not needed (A, L).
  - Arona stops buying the same goods, so production for him alone nearly ruined V2.
  - The free Memaus eat litter and end as Skrashers (T, V3); A warns of a Skrasher attack.
- **Contradiction:** the interval shrinks with every extra deck and every collection (once: W, base 4:40). V1 to V3 do not notice it, but in V3 the messages come about every 3 to 3.5 minutes, clearly below 4:40. That speaks for W. Measure it in the script.

## 10: The Siren Agency

- **Goal:** last administrator and all 48 decks (script). A reports the same: after the last collector falls, the rest of the station still has to be taken.
- **Start:** 100000 E and basic facilities (once: A). Three opponents who are allied with each other (script, V1, V2). Free decks lie between the players at first (once: V1).
- **Way** (A, unless noted):
  1. Hire everyone, monks for the penitents' money (V3 too). Buy sick bay, Security Control, cargo hold, recycler, Comsensor, Star Dock.
  2. Take one technical deck clockwise as a buffer and fill it with Security Columns, two of them at the lock.
  3. Go counter-clockwise, one opponent after the other, one deck at a time. Heal and promote in between.
  4. First opponent: beat the defence, then all fire on the collector.
  5. Second opponent: 35 fighters. Weapons weaken with distance, so take the decks by their locks instead of rushing the collector.
  6. Third opponent, the strongest: stop with one empty deck in between, add columns, a brig and a recycler, gather 50 fighters, let them run into the muster point, then the collector.
  7. Buy or claim every remaining deck. Grey decks on the map are claimed at the lock for free.
- **Other way:** many Security Scuzzers (36 to 50 at one muster point) took ground where 23 mixed fighters had failed (once: V2).
- **Attacks on the player:** V3 was breached at minute 53 and again around 70; V1 was left alone and opened the war. The side is not visible.
- **Events:** spies and bombs from early on (V1, V2, V3). A guild offers sabotage for 1000 E (V1, V2, V3).
- **Traps:**
  - Troops locked in behind a closing bulkhead are lost (T, V1, V2, V3).
  - A dead resident costs 1000 E (V2, V3).
  - Opponents take trade ships first (V1, V2, V3).
- **Time:** long. Fastest listed run about 68 minutes (speedrun.com, read from a search result only); full videos run 3.5 to 4.5 hours.
- **From the scripts:** every administrator starts with one segment, the player at 0 and the opponents at 4, 8 and 12, with all segments unlocked. The opponents fight the player only, never each other, and an administrator who loses the collector is out.
- **In this engine:** a station reaches 8 segments one way from its own start and 7 the other, so nothing is bought or taken across the seam opposite the start.
- **Gaps:** no video read here reaches the win, so the attack triggers of the original are not compared.

## Known bugs of the original

For the rebuild: do not copy these without a decision.

| Bug | Where | Source |
| --- | --- | --- |
| Gem Slugs freeze at a slug bath or cocktail table and die there | 9, everywhere | once: R (names the developer's own confirmation) |
| Ping-O-Tron: unfinished sick bay device that a Grey trader sells, customers can get stuck at it | 7 | R (unsure of the mission); W confirms it has no function |
| Foe status falls back to friend after some peace; own bulkhead open, the other shut, no attack possible | 7, 10 | once: T (several readers' reports) |
| Alien stuck in a door blocks the room until the door is replaced | everywhere | once: G |
| Traders accepted but never arriving, or several docks offered at once | 7, 10 | once each: V2, S1 |
| Security Scuzzers ignore marked convicts for a long time | 4 | once: V1 |
| Switching the temple off and on, or packing it up, breaks it for good | 8 | once: R |
| Crash in very large battles | 10 | once: V1 |
| Old drafts `Copy of mish01.txt` and `Copy of mish02.txt` lie in the mission folders; the game does not use them | 1, 2 | once: W |

## Open, to be read from the scripts

- 6: message and end after a missed delivery.
- 7 and 10: triggers and timing of attacks.
- 7: starting decks.
- 8: starting energy, whether the opponent needs monks and penitents.
- 9: formula of the rent interval; W also says AI players pay 100 E per rotation instead of 1000 E per 10.
