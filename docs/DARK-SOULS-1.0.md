# Dark Souls 1.0

Research notes for a "Dark Souls 1.0" rules option: the game as it was on the disc in 2011, before the 1.04/1.05
balance patch, the 1.06 Artorias patch and the later fixes. Started 2026-12-15 on branch `dark-souls-1.0`.

This file is the dissection: what 1.0 does differently from the final game, how sure we are, and whether a 1.0
recreation should bring it back. Nothing here is built or tested in the game yet.

## How it was compared

The source is the North American PS3 disc (Dark Souls (USA) (En,Fr,Es), the version 1.00 data on the disc).

1. The disc's encrypted parts were decrypted with the public RPCS3 key set:
   - the scripts (SDAT);
   - the executable (EBOOT.BIN, SELF).
2. The game archive (dvdbnd) was unpacked. File names come from Remastered's loose file tree.
3. Every gameplay format was read in both byte orders and compared, field by field, with the final PTDE data:
   - params;
   - event scripts and map layouts;
   - player, enemy and talk state machines;
   - AI Lua;
   - animation events;
   - the executable's code.
4. The official FromSoftware patch notes (Japanese originals) and the community's records served only as a
   checklist of where to look, never as the source.

Every params value that differs between 1.0 and PTDE holds the PTDE value in Remastered as well (8,587 of 8,587
checked). A single table of 1.0 values therefore restores both games.

The PS3 data matches the "before 1.04" values that the Japanese wikis recorded in 2011, for example:
- Dragon Greatsword 360;
- curse levels 25%/12.5%/6%;
- Hornet Ring x1.5;
- Homeward Bone 800 souls;
- rat humanity 1%.

The research tools and the raw outputs are kept outside the repository, in `_reference/ds1-v100`. They hold
console keys and FromSoftware data, and neither belongs in a public repository.

Labels used below:
- **Restore**: deliberate 1.0 design. A recreation brings it back.
- **Keep final**: a 1.0 bug or exploit that the patches fixed.
- **Your call**: either reading is defensible, so the choice is made by taste.
- **Online**, **DLC**: out of scope for the rules option; keep final.

## The short version

What made 1.0 harder, in order of how much a player feels it:

1. **Fewer souls and almost no free humanity.**
   - About 140 enemy types paid less, typically 60% of final. Catacombs skeletons, ghosts and slimes paid
     nothing at all.
   - Bosses paid much smaller bonuses, for example:
     - Bell Gargoyles 1,500 instead of 10,000;
     - Capra Demon 1,200 instead of 6,000;
     - Gwyn 50,000 instead of 70,000.
   - No boss gave Humanity, Twin Humanities or a Homeward Bone.
   - The hidden humanity points from kills hardly ever added a humanity. The thresholds after the first were
     150 ... 65,000 instead of 105 ... 300.
2. **Tougher enemies.**
   - HP was higher on 42 rows, for example Hollows 88 instead of 53 and Balder Knights 190 instead of 108.
   - Poise was higher on 66 rows, for example Mimics 200 instead of 65 and Heavy Knights 200 instead of 130.
   - Heavy Hollow Soldiers had 120 stamina instead of 50.
3. **More aggressive enemy AI.**
   - When they noticed you, 26 enemy types walked toward you instead of turning to face you and waiting. These are
     every kind of Hollow, the Forest Hunters, Darkwraiths, rats, the Basilisk and others.
   - Several groups started fighting from much farther away:
     - the Demon Ruins Capra pack;
     - the Lost Izalith Bounding Demons;
     - Darkwraiths;
     - Royal Sentinels.
   - The Bounding Demons also all attacked at once.
4. **Different weapon balance.** Elemental weapons (Fire, Lightning, Chaos) were stronger; stat-scaling infusions and
   most boss weapons were weaker.
5. **Different spells.**
   - Stronger: Force broke guards, Iron Flesh, Magic Shield, homing soulmasses, soul spears, Tranquil Walk.
   - Weaker: Firestorm, the Lightning Spear family.
6. **Harsher rules.**
   - Curse stacked: each new curse halved max HP again, down to about 6%.
   - Absolution cost 2,000 souls per level instead of 500.
   - Joining the Warriors of Sunlight needed Faith + 5 × co-op wins of at least 50, instead of 25.
7. **Thinner shops and drops.**
   - Andre sold no arrows or bolts, the female merchant and Domhnall no ordinary ones, the Giant Blacksmith only his
     special ones and no titanite or smithboxes. The Burg's male merchant, the Crestfallen Merchant and Andre's
     Titanite Shards were the same as in final.
   - Vamos had no shop.
   - Drops were rarer, and luck (item discovery) mattered for many more of them.
   - No drop was guaranteed after repeated kills.
8. **A few boss differences.**
   - Gwyn turned almost three times as fast, attacked from wider angles and never paused to circle after his
     strings.
   - The Four Kings always ran when far away, their large dark blast could not be blocked, and the next King came
     after 30 s instead of 40 s.
   - The Hellkite strafed the Undead Burg bridge from the start.
   - Seath gave you 45 s instead of 20 before the forced capture.

9. **Less carrying capacity, and a stricter roll.**
   - Max equip load was Endurance + 34 instead of Endurance + 40.
   - The roll weight classes switched at exactly 25%, 50% and 100%: in 1.0, a load of exactly 25% was already a
     medium roll.
   - The Dark Wood Grain Ring's flip worked up to 50% load, instead of 25%.
10. **Humanity found fewer items.** Item discovery from humanity rose much more slowly: x1.59 at 10 humanity, against
    x2.1 in final. It reached the x2.1 cap only at 30 humanity.

**Level-up costs did not change.** The 1.0 executable runs the same routine with the same constants: cost =
0.02L³ + 3.06L² + 105.6L − 895 from level 13, the same table below it. For example, level 20 costs 2,601 souls and
level 50 costs 14,535 in both versions. No patch note mentions a change either; the official 1.04 note only made
the level-up menu show the cost of the next level. "More souls to level" is the memory of a much lower soul income.

## The Demon Ruins / Lost Izalith rush

**This is data, not a code fault, and it restores exactly.** Neither version has an event script that wakes or
groups these demons. It comes from the AI parameter row each enemy uses (NpcThinkParam, chosen per enemy in the
map file) and from where the map file places the enemies.

### The Capra Demon pack by the Demon Ruins bonfire

Seven Capra Demons stand together on the floor 12-38 m from the Demon Ruins bonfire: five normal ones and two that
appear only in a Gravelord-cursed world.

| | 1.0 | final |
|---|---|---|
| AI row | 224000 | 224003, new in the patch: "strictly defensive" |
| distance at which a demon that has seen you starts fighting | 25 m | 9 m |
| chase leash (gives up at / returns home at) | 75 m / 50 m | 30 m / 20 m |
| on noticing you | walks toward you | turns toward you |
| poise | 90 | 45 |

The pack is 30 m wide. Walking from the bonfire toward it, 1.0 puts 3, then 4, then 6, then all 7 demons inside
their fighting radius, and they chase you all the way back to the bonfire. Final puts 0, 1 or 3 in range, and those
give up after 20-30 m.

The patch also moved three more demons away:
- a sixth demon that stood on the bonfire's own floor, 32 m away (85 m off, with a new "super defensive" 7 m row);
- one demon 22 m away;
- one cursed-world demon 72 m away.

Row 224000 is unchanged in final. Pointing the pack back at it, or writing its values into the new rows, restores
the 1.0 behaviour exactly; moving the three demons back restores the layout.

### The Bounding Demons in the Lost Izalith lava field

There are 29 of them around the Lost Izalith bonfire, all on AI row 342100.

| | 1.0 | final |
|---|---|---|
| distance at which one that has seen you starts fighting | 30 m | 12 m |
| team attack limit | none: they all attack together | 100: they take turns |
| bystander role | off | on: the others circle |

Their sight (50 m) and hearing (10 m) are the same in both versions. Players in 2011 described the patch as "aggro
range cut by 90%", which matches 30 m to 12 m and the turn-taking. 11 of the 29 were also moved, 10-101 m. In 1.0
the densest spot has 5 within 30 m of each other.

The seven Taurus Demons of the Lost Izalith ambush and the Demon Ruins Taurus Demons are identical in both versions.

**Restore** both, high confidence. This is the user's own example of 1.0 to keep, and the data shows it was
designed that way.

## Everything that differs, by area

The "where" column says which kind of game data holds each change. The full field-level lists are in the research
folder.

### Souls, humanity and progression

| Difference (1.0 vs final) | Where | Label |
|---|---|---|
| Enemy souls: 138 rows lower in 1.0, about 0.6x. Two rows higher: the Anor Londo rock-throwing Giant 3000 (1000) and a Depths Butcher black phantom 500 (150) | NpcParam | Restore |
| Boss soul bonus lower for all 18 bosses (table in the research notes) | GameAreaParam | Restore |
| Bosses give no Humanity, Twin Humanities or Homeward Bone (final added 27 rewards in common event 970); no Homeward Bone for the second Bell or for leaving the Painted World | event scripts | Restore |
| Hidden humanity points: thresholds after the first, 150 ... 65,000 (final 105 ... 300); Undead Burg Hollows give 2 points (6); Catacombs skeletons and Bonewheels give none | GameAreaParam, NpcParam | Restore |
| Host receives only part of the boss souls in co-op (official 1.04 note) | code, not located | Open |
| Level-up cost | code | No difference |
| Feeding Frampt/Kaathe: every good is worth 100 souls (final grades them: Humanity 1000, boss souls 4000-40000) | EquipParamGoods.sellValue | Your call (may be a placeholder; harmless) |
| Firelink bonfire kindled to 30 once Lord Souls are placed in the Lordvessel, as Anastacia's event 11020558 ends (final: after her prayer, which that event's state brings when the player comes near); the Firelink Altar bonfire kindled to 10 (final: 30, when the sealed gate opens) | event scripts | Restore |

### Enemies

| Difference | Where | Label |
|---|---|---|
| HP higher on 42 rows | NpcParam | Restore |
| Poise higher on 66 rows | NpcParam | Restore |
| Heavy Hollow Soldiers' stamina 120 (50) | NpcParam | Restore |
| Black-phantom enemies at normal HP and defence (final gives them 2x HP and 1.2x defences) | SpEffectParam 7100 | Restore |
| Armored Tusk lightning defence 149 (34) | NpcParam | Restore |
| 26 enemy types (Hollows, Forest Hunters, Darkwraiths, rats, the Basilisk...) walk toward you on alert or first sight; final turns them to face you | NpcThinkParam | Restore |
| Ranged Hollows and Man-serpent mages take the "surrounding" role | NpcThinkParam | Restore |
| Demon Ruins Capra pack, Bounding Demons (see above) | NpcThinkParam, map | Restore |
| Darkwraiths start fighting at 25 m (20); Royal Sentinels 20 m with a 35 m leash (15 m, 20 m) | NpcThinkParam, map | Restore |
| Undead Burg Hellkite strafes the middle and the Parish end of the bridge from the start; final waits until the ladder shortcut is down; three bridge soldiers stood mid-bridge | event scripts, map | Restore |
| Forest Hunter bandits respawn | NpcParam, events | Restore |
| Shiva and his bodyguard can become wandering phantoms; team "hostile ally" | NpcParam, events | Keep final (decided 12-15 and 12-16) |
| Sen's Fortress roof giant: its own AI aims the firebombs at its target; final uses six fixed target areas chosen by events from the host's position (part of the co-op sync rework) | AI Lua, events, BehaviorParam | Your call: 1.0 design, but restoring it needs three kinds of data and probably breaks co-op sync |
| Small rats' hitbox 1.21 m tall (1.61): low attacks miss more | NpcParam | Your call (feels like a bug) |
| Mimic grab reach (lower Y range 0.09 vs 0.2) | ThrowParam | Your call |
| Gravelord curse black phantoms exist exactly while black tendency > 50 (final: at least 600 s, plus a ban flag) | event scripts | Online |

### Bosses

| Difference | Where | Label |
|---|---|---|
| Gwyn turns at 400 deg/s (145) | NpcParam | Restore |
| Gwyn starts attacks from 30-60 degrees (final 20-40) and has no 1.8 s strafe after his strings | AI Lua | Restore |
| Gwyn's slashes: damage level 2 (1) and 60 stamina off a blocking player (40) | AtkParam_Npc | Restore |
| Four Kings always run when far (final walks 60% of the time) | AI Lua | Restore |
| Four Kings' large dark blast cannot be blocked | AtkParam_Npc | Restore |
| Next King every 30 s (40 s) | map generator | Restore |
| Seath's first encounter: 45 s before the forced capture (20 s) | AI Lua | Restore |
| Hellkite's travelling fire 230 (150) | AtkParam_Npc | Restore |
| Every other boss's AI, attacks and fight script are identical | | |

### Player: weapons, armour, spells

| Difference | Where | Label |
|---|---|---|
| Infusions: elemental paths stronger (Fire/Chaos/Lightning growth), stat paths weaker (no growth on Str/Dex/Int/Faith multipliers, different scaling curves and per-path Str/Dex splits); Chaos split evenly physical/fire | EquipParamWeapon, ReinforceParamWeapon, CalcCorrectGraph | Restore |
| Boss and rare weapons weaker, e.g.:<br>• Black Knight weapons 205/213/230 (220/229/245)<br>• Dragon Greatsword 360 (390)<br>• Greatsword of Artorias 158 (178)<br>• Great Lord Greatsword 231 (256)<br>• Giant's Halberd 110 (140) | EquipParamWeapon | Restore |
| Black Knight Greataxe motion values 100/120 (80/100) and stamina 30/42 (35/48); Claymore one-handed charge 135 (125) | AtkParam_Pc, BehaviorParam_PC | Restore |
| Guard-counter thrusts (thrust swords, spears) cost 20-30 stamina (32-48) | BehaviorParam_PC | Restore |
| Catalysts: Ascended Pyromancy Flame 154 (96, the official "Pyromancy Flame magic adjust" note); Thorolund 50 (65); Velka's Talisman 120 (110); Darkmoon Talisman curve | EquipParamWeapon, CalcCorrectGraph | Restore |
| Shields: Eagle Shield 100% physical (95%), Sunlight Shield resistances 90 (60), small stability changes | EquipParamWeapon | Restore |
| Armour: Crystalline set less than half the physical defence; Gold-Hemmed, Antiquated, Painting Guardian and the knight sets more magic/fire; Silver Knight and Brass less | EquipParamProtector | Restore |
| Firestorm 180 (320); Chaos lava 125 (200); Lightning Spear family 200-110 (270-180) | AtkParam_Pc | Restore |
| Soul Spear-type projectiles stronger; Crystal Soul Spear 255 (280) | AtkParam_Pc | Restore |
| Force and Wrath of the Gods stamina damage 500 (150): they break guards | AtkParam_Pc | Restore |
| Iron Flesh takes 0.3x of every damage type (final 0.6x physical only) | SpEffectParam | Restore |
| Poison/Toxic Mist build-up 20 (10); Acid Surge shorter; Sunlight Blade 150 (180); Power Within also adjusted by magic/faith | SpEffectParam, Bullet | Restore |
| Greatsword of Stone weapon art and the Stone Knight gravity field: 15 m and 15 s (4 m, 8 s) | Bullet | Restore |
| Magic Shield and Strong Magic Shield last 25 s (15); Strong Magic Shield's guard state differs | SpEffectParam | Your call: FromSoftware filed these under "defects" in its 2011-10-17 notice, but the data is plain numbers |
| Tranquil Walk of Peace 30 s over 10 m (10 s, 4 m) | SpEffectParam, Bullet | Your call (same notice) |
| Ring of Fog: no camouflage distances (final 17/12 m) and lock-on rules | SpEffectVfxParam, code | Your call (same notice) |
| Homing Soulmass and Homing Crystal Soulmass: per-orb damage 100 (95) and 160 (115); the bullets have no attack id and no range on the homing stage | AtkParam_Pc, Bullet | Keep final, all of it (decided 12-16, call 9) |
| Hornet Ring criticals x1.5 (x1.3); Mask of the Father +15% equip load (+5%); Mask of the Mother +15% HP (+10%) | SpEffectParam | Restore |
| Curse stacks: levels 2/3/4 cut max HP to 25%/12.5%/6% (final 50% at every level) | SpEffectParam | Restore (harsh, but deliberate per-level data) |
| Red Sign Soapstone and (Cracked) Red Eye Orbs usable in hollow form | EquipParamGoods | Online (PTC's own invasion rules decide) |
| NPC summons have 0 humanity (Solaire 5, Lautrec 8...): slightly frailer | CharaInitParam | Restore |
| Grant: attack 125 (130), and it scales with Dex 116 instead of Faith | EquipParamWeapon | Restore the attack; keep the Faith scaling (a data entry error the official 1.04 list fixes). Decided 12-16 |
| Logan's Catalyst uses the Darkmoon Talisman's scaling curve | EquipParamWeapon | Keep final (data error) |
| Bonewheel Shield stamina costs shifted onto the wrong actions (first light attack 0, "fall loop" 65) | BehaviorParam_PC | Keep final (misaligned table) |
| Crystal Ring Shield's magic sword behaviour category | BehaviorParam_PC | Keep final (official fix) |
| Silver Knight Straight Sword special attribute 6 and not buffable | EquipParamWeapon | Keep final (call 12) |
| Some weapons on different upgrade paths (Club, Silver Knight Shield and 29 others) | EquipParamWeapon | Restore (checked in game, call 13) |

### Player: movement and actions

| Difference | Where | Label |
|---|---|---|
| Two-handed greatsword R1 chain recovers sooner: next R1 6-8 frames, roll 4-6 frames, other actions 2-4 frames earlier (Bastard Sword, Claymore, Flamberge, Zweihander-class greatswords, Black Knight Sword, Artorias and others) | TAE (c0000 a25) | Restore |
| Two-handed great axe R1 recovers 1-4 frames sooner | TAE (c0000 a32) | Restore |
| Parry whiff (the base parry animation, a00 110): right-hand attack cancel at 15 (17). Every shield's and parrying weapon's own parry (5100/5102/5103 of its type) is the same in both; 110 is played only by one state reached through an internal request (35) | TAE | Keep final (decided 12-16, call 20) |
| Sorceries: the second half of a cast plays on the upper body; final plays it on the whole body. The cast's own animation still holds the legs until its frame 41, in both (tested 2026-12-16) | c0000.esd | Keep final (decided 12-16, call 16) |
| Guard is stricter: no parry while the guard is up (official 1.06 note: "You can now parry while blocking"); no buffered rolls, attacks, magic or items while guarding; no deflect straight from raising the guard; final also added cancel windows to idle and guard animations | c0000.esd + TAE (must go together) | Keep final (decided 12-16, call 17) |
| Spells and three item uses can be cancelled from frame 0; final added a "no early cancel" flag to 91 casts | TAE | Keep final (looks like the official "infinite use of magic" exploit fix) |
| A short throw immunity after knockdowns and after being backstabbed or riposted does not exist; final added it | TAE + SpEffect 39 | Keep final (the backstab-lock fix) |
| Landing on a "slope" takes no landing animation: the fall goes on down the slope and lands on flatter ground (the fall's height counted from where it began, so a long slide can reach the 20 m fall death). Final lands where the slope is touched, but forbids rolling out of hits, landings and other recoveries there. "Slope" (IsSlope) is the body's slide speed: ground steeper than 35 degrees, and about a third of a second after leaving it | c0000.esd | Keep final (decided 12-16: too niche) |
| Plunging attack possible with a two-handed bow | c0000.esd | Keep final |
| Special stay animation can loop forever | c0000.esd, enemycommon.esd | Keep final |
| Bonfire warp: a pending sit-down can override the warp | c0000.esd | Keep final |
| Equip load 34 + Endurance (final 40 + Endurance); weight classes switch at >= 25%/50%/100% (final >); the Dark Wood Grain Ring's flip works below 50% (final 25%, official 1.06 note) | code | Restore |
| Roll i-frames, backstep, every attack's hit frames, parry windows, backstab/riposte attacker animations | | No difference |

### Items, drops, shops and NPCs

| Difference | Where | Label |
|---|---|---|
| Luck (item discovery) multiplies many more drops; final turned luck off for them and raised their base chance instead, e.g.:<br>• Maneater Clam Twinkling Titanite 3%/6% (20%/30%)<br>• Royal Sentinel chunk 2% (8%)<br>• Dragon Scale 1% (5%)<br>• Eye of Death 1% (6%)<br>• rat humanity 1% (3-5%) | ItemLotParam | Restore |
| Item discovery from humanity is lower: x1.59 at 10 humanity, x2.1 only at 30 (final x2.1 at 10) | code | Restore |
| Crystal lizards: 1 Twinkling Titanite 90% of the time (always 2) | ItemLotParam | Restore |
| No pity counters: no guaranteed drop after N kills (Titanite Catch Pole, Gargoyle Halberd, Symbol of Avarice, Fang Boar Helm, Sack); the Necromancer drops no Skull Lantern, Egg Carriers no Egg Vermifuge | ItemLotParam | Restore |
| Bell Gargoyles' drop lot holds halberd, shield and helm (3% each) | ItemLotParam | Restore |
| Drops from lizards, tails, Black Knights, Gargoyles and the Blighttown snipers fall on the ground where the enemy died; final puts them straight into the host's inventory | NpcParam + event scripts | Your call: 1.0 design, but drops can fall into lava or off ledges |
| Shops: no arrows or bolts from Andre, no ordinary ones from the female merchant (Fire and Poison Arrow stay), Domhnall or the Giant Blacksmith (Moonlight and Dragonslayer Arrow, Lightning Bolt stay); the male merchant's six kinds (rows 1123 to 1128) and the Crestfallen Merchant's are 1.0's own; no smithboxes or titanite from the Giant Blacksmith; no Bottomless Box from the male merchant; Vamos has no shop; the female merchant's Purging Stone, Domhnall's Master Key, Ingward's Transient Curse and Oswald's Homeward Bone are final's additions too | ShopLineupParam, talk ESD | Restore (decided 12-16, call 15) |
| Prices: Homeward Bone 800 (500); Oswald's Indictment 2000 (200), Purging Stone 4000 (3000) | ShopLineupParam | Restore, but Oswald's Indictment stays 200 (decided 12-16) |
| Absolution 2000 x level (500) | talk ESD | Restore |
| Warriors of Sunlight: Faith + 5 × co-op wins >= 50 (25) | talk ESD | Restore |
| Kirk drops after 3 encounters (2) | ItemLotParam | Restore |
| Crystal Cave's two hint messages hidden | event scripts | Restore |
| Six bonfires cannot be warped to (added in 1.06) | code/params, being checked | Your call (DLC-era QoL) |
| Firelink rescue chest: returns only lost keys and lord items (28 kinds), with data errors; final 70 kinds | event scripts, ItemLotParam | Keep final (a safety net, not difficulty) |
| Quest and NPC bugs (Solaire stalls in NG+, shared covenant reward flags, Griggs and Logan, Eingyi's lines, Shiva's talk while you are a phantom, Quelana refusing an Ascended flame, Laurentius hittable while freed, Siegmeyer vanishing from Sen's, Catacombs skeletons immortal after their necromancer dies, Sunlight Maggot drop lost on reload, the Bed of Chaos floor reloading half-broken, Chaos Eaters under the map, mimic wake-ups, Snuggly's unlimited trades) | event scripts, talk ESD | Keep final |
| Sin for killing a covenant leader does not exist (1.0 only breaks the covenant) | event scripts | Your call (Indictment is online) |

### Code

The PS3 executable (PowerPC) was paired with PTDE's (x86) routine by routine. Pairs were found through the
gameplay constant table, shared constants and the Lua function names. Addresses are PTDE first, then PS3.

**Restore:**

| Difference | Final | 1.0 |
|---|---|---|
| Max equip load: Endurance × 1.0 + 34 (final + 40). The base is one writable value in both. A debug option can set it to 1e8. | 0xEAA4C0, base at 0x12DF51C | 0x366A14, base at 0x197B49C |
| Weight class: > 25% medium, > 50% heavy, > 100% overloaded in final; >= in 1.0 | 0xEA3660 and 0xDBF530 (strict) | 0x3671B8 (inclusive) |
| Dark Wood Grain Ring (the routine's ring flag): the flip roll in the 25-50% band too | 0xEA3660/0xDBF530: medium roll | 0x3671B8: flip |
| Humanity → item discovery | 0xEA51E0: 1.5 + 0.075(h−1) up to 5, then 1.8 + 0.06(h−5), cap 2.1 at 10 | 0x364730: 1.2 + 0.0429(h−1) up to 15, then 1.8 + 0.02(h−15), cap 2.1 at 30 |

The ring flag is almost certainly the Dark Wood Grain Ring, given the official 1.06 note.

**Keep final:** fall damage. The formula is the same in both, (height / 20)² times an equipment factor, nothing below
5 m, death from 20 m. 1.0 skips a clamp, so with one equipment value between 99 and 100 a 5-20 m fall did no damage.

**Platform:**
- The AI Lua garbage collection interval, 0.3 s on PS3 and 0.5 s on PC.
- PTDE's anti-cheat level clamp.
- Debug menus.

**Identical:**
- the level-up cost;
- defence from stats and the defence reduction curve;
- the damage total, including the counter-hit x1.4;
- stamina from Endurance;
- the Dex casting curve;
- chaos weapons' humanity bonus;
- NPC fall damage;
- the quit/disconnect penalty;
- every value in the gameplay constant table except the equip load base above.

Neither version has soul memory. The Lua functions the scripts can call are the same set, apart from one DLC
function.

**Not located:** the host's share of boss souls in co-op and the Cracked Red Eye Orb on a failed invasion (both
official 1.04 notes, both online), stamina and poise regeneration, and the backstab/parry checks. The last three are
mostly data, and that data matches.

**Remastered:** its routines and addresses still have to be found. The PTDE pairs above tell us what to look for.

### Out of scope

- **Online, keep final:**
  - vagrants (1.0 has only test data for them);
  - network smoothing distances;
  - the co-op sync rework (host-only quest steps, network authority, fixed waits);
  - matching rules.
- **DLC, keep final:**
  - Artorias of the Abyss and everything that supports it, including Darkroot's entrance and the Dried Finger;
  - the throw immunity flag's DLC name.
- **No gameplay effect:**
  - a PS3-only dummy state machine in every map's character bundle;
  - two unused talk scripts;
  - the per-map Lua name lists.

## Your calls

The items marked "Your call" above, gathered here, with the decisions of 2026-12-15 and the research of 12-16.

1. **Ground drops:** drops from crystal lizards, tails, Black Knights and Gargoyles land on the ground in 1.0 and can
   be lost; final hands them to you. **Decided: on the ground** (phase 2). In a Prepare to Co-op session with
   other players in it, the co-op's own guard puts such items in the inventory; with FPS Unlock alone, outside a
   session, hosting with nobody else in the world (decided 12-17), or with the player's `OneTimeDrops` at `floor`
   or `off` (12-18), they stay on the ground.
2. **Magic Shield, Strong Magic Shield, Tranquil Walk, Ring of Fog:** FromSoftware called these "defects" before the
   1.04 patch, but the 1.0 values are ordinary numbers. **Decided: 1.0 behaviour.**
3. **The Sen's Fortress firebomb giant:** 1.0 aims at its target; restoring it is a large job and works against
   co-op sync. **Decided: it aims at its target** (phase 3).
4. **The slope rule** for landings and rolls, on ground steeper than 35 degrees. **Decided 12-16: keep final**
   (too niche). Read from the scripts and the game's code, not built or tried.
5. **Small rats' hitbox:** **restore** (1.21 m). **The Mimic's grab reach:** keep final.
6. **The flat 100-soul feeding value** for Frampt and Kaathe: keep final.
7. **The six bonfires** that only 1.06 made warpable (Depths, Undead Parish, Painted World, Tomb of the Giants,
   Duke's Archives, Crystal Cave): **restore**, left out of the warp menu. Resting at them still lights them.
8. **Shiva's wandering phantom flag:** keep final. In 1.0 it made Shiva and his bodyguard untouchable wandering
   ghosts in a guest's game while they attacked the host. **Killing a covenant leader gives sin:** keep final.
9. **Homing Soulmass:** all of 1.0's extra damage (per orb 100 for Homing Soulmass, final 95; 160 for Homing
   Crystal Soulmass, final 115) is in its attack rows. The bullet values give the floating orbs final's DLC-era
   attack rows and a launch range; they came with the official fix of "the soulmass flew at the caster".
   **Decided 12-16: keep final, all of it** (the bullets and the attack rows): an exception to "1.0 where it is
   reasonable". Tested 2026-12-16 (PTDE with the 1.0 rules on, INT 40, Sorcerer's Catalyst, the Burg's hollows; only the two
   held Bullet 3040 values written by hand between casts, the bullet trace on): with 1.0's values as with final's,
   the cast made five orbs, they followed the caster through 22 m of hops, launched (each orb becomes a 3050) and
   killed a hollow. Nothing flew at the caster in these casts. So 1.0's spell works; the bug of the official fix
   did not show with one hollow at a time (not tried: several targets, a target that dies or leaves, other
   players).
10. **Hollow invasions, the Gravelord phantom timer, the host's boss-soul share and the Cracked Red Eye Orb, free
    play's rules:** keep final.
11. **The Painted World exit** (respawn in front of the painting, no Homeward Bone), **the Chaos Servant door**
    (the covenant from both sides) and **the Painted World's undead dragon** (stays awake once woken): restore.
    **Decided 12-16:** the door's "won't open" message comes from both sides too, as in 1.0.
12. **The Silver Knight Straight Sword:** its "mystery effect" is a lightning hit-effect tag on a sword with no
    lightning damage (the only one of 120 such weapons), which also kept resins and buffs off it. Keep final for
    the tag; its 1.0 attack (165) is a separate balance change and is restored. Its 175 in final came with 1.04's
    broad buff to unique weapons (the Silver Knight Spear 155 to 163, for example), not as amends for the tag.
    Kept as built.
13. **The 29 upgrade paths** (the Club, the bows, three shields): every 1.0 path is in the final data with the same
    levels and materials, and held back they gave weapons of neither game. Restored. The 56 unused armour values
    stay final (no effect). Tested 2026-12-16 in PTDE's equipment menu, switching the rules while playing: Club+15
    217 (1.0) and 182 (final), Magic Club+10 162 + 177 and 136 + 149, Lightning Warrior's Round Shield+5 100 + 100
    and 80 + 80, each the computed value of its game.
14. **Shiva's group's team type:** 1.0 makes the Darkroot group Hostile Ally (team 9) instead of Enemy (team 6).
    Against the host both act the same; Hostile Ally cannot hit or be hit by white phantoms, does not target NPC
    summons or invaders, and can trade stray hits with Darkroot's enemies. In Prepare to Co-op guests are team 1, so
    it hardly matters there. **Decided 12-16: keep final.**
15. **Shops:** **Decided 12-16: 1.0's shops.** Every row final added is hidden, the female merchant's Purging Stone,
    Domhnall's Master Key, Ingward's Transient Curse and Oswald's Homeward Bone included (nothing on the main path
    needs the Master Key). Exception: Oswald's Indictment keeps final's price, 200; his Purging Stone is 1.0's
    4000. How the shops behave when the rules switch: see Status, rules version 6.
16. **Walking while casting:** in these games the cast animation's own flags hold the legs just as long as in final
    (see Status, phase 4): only the legs' pose differs. **Decided 12-16: keep final.** Taken out of phase 4.
17. **The stricter guard:** the parry while blocking, the left-hand attack from the guard, presses buffered while
    guarding, a spell or item buffered after a block stagger, which input wins when the guard is released, and the
    spear and rapier guard counter against a roll. **Decided 12-16: keep final.** Taken out of phase 4.
18. **Grant:** **decided 12-16:** 1.0's attack (125, final 130), with final's Faith scaling (1.0 put the 116 on Dex
    by mistake).
19. **The Four Kings every 30 s** (final 40 s): **decided 12-16: restore** (in phase 2's map layout).
20. **The missed parry:** 1.0 opens the right-hand attack cancel of the base parry animation (a00 110) at frame 15,
    final at 17 (67 ms). The parries players make use their shield's or weapon's own animations, which are the same
    in both, so the change would rarely if ever show. **Decided 12-16: keep final** (rules version 7).

## Where it lives

**Decided 2026-12-15:** in both mods. People who play without Prepare to Co-op get it too.

- **FPS Unlock** (alone): the `DarkSouls10` setting, on its own "Game rules" page of FPS Unlock Settings. It can be
  switched while playing and applies at once. On Remastered it keeps the game offline while it is on (StartOffline
  is forced on, and the title menu's Log In stays offline), so 1.0 values never meet FromSoftware's servers there.
  Beside PvP Overhaul the game's own launch setting decides, and the rules wait for a run that starts offline.
- **Prepare to Co-op:** the same setting, as a row of the Co-op page (the FPS Unlock's "Game rules" page is not
  shown). **The host decides for its world:**
  - Everyone in a host's world plays by the host's rules while there: a co-op guest, an invader, a blade of the
    Darkmoon, a Forest Hunter. The welcome carries them (WelcomeMore3), then the host's state every second
    (StateMore8). At home, or alone, each player's own setting applies again.
  - A knock says whether the game can play by them, with the table's version (HelloMore5).
  - While a world plays by the 1.0 rules, a game that cannot (an older Prepare to Co-op) is turned away. A co-op
    guest is told to update (kVersion); an invader, blade or Forest Hunter is refused and tries another world.
    A group invasion says it for the whole group in its ask (GroupAskMore4), and is refused there, before the group
    leaves its own world.
  - A host who turns 1.0 on while such a player is already in its world plays the final game's rules until they
    leave, and is told so.
  - An older host sends none of this: its world plays the final game's rules, for everyone in it.
  - The free play world always plays the final game's rules, between worlds too: it has no single host.
- **Mixed versions keep working.** The additions sit behind the last part of each message, so older games read
  only what they know. Players with 1.0 off and players with it on share worlds by the host's choice.
- **Matchmaking is never filtered by the rules.** A player arriving in a world on the 1.0 rules is told so (even
  when their own setting is the same); a player whose own setting is 1.0 is told when a world plays the final
  game's; and everyone in a world is told when the host switches.
- **The activity census counts it.** A host's lobby says `ptdesc_v100` = 1 while its world plays by the 1.0 rules,
  0 otherwise, and changes with it. The census counts worlds and players on each, now and over the last 7 days
  (world minutes and player minutes), and the activity page shows them once any world says.

## How it would be built

**Nothing from the PS3 disc is shipped.** The mod carries only our own tables of numbers and small patches, written
from these notes. It applies them in memory after the game loads its own files, as the mod already does elsewhere.
Both games get the same tables:
- **Params:** every final value involved is identical in PTDE and Remastered.
- **Fields:** they are named in the tables, not given as byte offsets, because three params (EquipParamWeapon,
  EquipParamGoods, ReinforceParamWeapon) are laid out differently in Remastered.
- **Code:** patches need each game's own addresses.

Suggested phases, from most effect for the least risk:

1. **Numbers.**
   - The params table: about 3,700 field values, out of the 8,587 that differ. The other 4,800 are vagrant item
     ids and menu sort orders, and 41 belong to debug test characters. The few "Keep final" rows come off that count.
     Most of the 3,700 are the infused weapon copies.
   - The Demon Ruins and Lost Izalith AI rows: row 224000's values into 224003/224004, which only those 11 Capra
     Demons use, and row 342100 back.
   - The three code values: equip load base, inclusive weight classes with the Dark Wood Grain Ring band, and the
     item-discovery curve.

   This alone carries most of what players remember: souls, humanity, enemy toughness, the AI aggression, weapon
   and spell balance, drops, shops and prices.
2. **Map and event changes.**
   - Move back the demons the patch moved.
   - Remove the boss Humanity and Homeward Bone rewards.
   - The Hellkite from the start.
   - Firelink and Altar kindling.
   - The Four Kings' 30 s.
   - The Crystal Cave hints.
   - Forest Hunter respawns.
   - Ground drops, if you choose them.
3. **Scripts.**
   - Gwyn, the Four Kings and Seath (constants in their AI scripts).
   - Oswald's 2,000 and the Sunlight 50 (talk scripts).
   - Vamos without a shop.
4. **The player's actions.**
   - The greatsword and great axe recovery frames.
   - (The parry whiff, walking during sorceries and the stricter guard were built too, and taken out again: kept
     final, 12-16.)

**Each phase is testable on its own in the game. Phase 1 can go in a release by itself.**

## Open

- The Four Kings every 30 s: in the map's data (read back from the game), not yet seen in a fight.
- A live switch and an event already waiting: **decided 12-16: restart it while it waits, where that is safe**
  (rules version 8, below).

## Status

**Phase 1 (numbers)** is built and was tested in both games. The table is now 3278 values: the 12-15 answers, the
29 upgrade paths, the sword's attack, the shops, the firebomb giant's three throws (phase 3), and the 12-16
decisions (Grant's attack; Homing Soulmass's attack rows final; the last four shop rows hidden; Oswald's Indictment
at 200).

**Phase 2 (map events)**, built 2026-12-16 (FPS Unlock 9c1ca93 onwards, Prepare to Co-op eb25104 onwards):
- **Event rules:** 71 instructions of the map scripts (81 with phase 3's ten for the firebomb giant), named by their
  content (event, bank, id, arguments) in a table generated from both games' files. Under the 1.0 rules each one is
  swapped for its own dispatch: the running event points at our copy of the instruction and our arguments, then
  back. Nothing in the script is written.
  - The Hellkite strafes the bridge from the start.
  - Firelink's bonfire kindles to 30 once Lord Souls are placed (as Anastacia's event 11020558 ends), without
    waiting for her prayer; placing the Lordvessel itself does not kindle it. The Firelink Altar stays at 10.
  - The Painted World exit respawns you in front of the painting; its undead dragon stays awake once woken.
  - The Chaos Servant door needs the covenant from both sides, and from rules version 6 its "won't open" message
    shows from both sides (five instructions of event 11410341: the client branch's buttons for both sides answer).
  - The Forest Hunters respawn.
  - The 24 ground-drop lots are no longer handed out by scripts (their enemies drop them on the ground).
- **Hooks:** PTDE hooks the event dispatcher's one call (0xBBF468). On Remastered, Prepare to Co-op owns that call
  (0x7D414A) and runs the swap around each step; the FPS Unlock alone hooks it itself.
- **Warp list:** the six late bonfires are left out of the menu (PTDE: the list and count stop after 14 entries;
  Remastered: their flag reads answer "not set" to the menu alone).
- **Ground drops in a session:** Prepare to Co-op's one-time drop guard knows these lots, so a session still hands
  them out on the enemy's death, into the inventory.
  The floor drop and the script's award count as one drop: a switch after the kill, or a guest's trip home from a 1.0
  world, does not hand it out again. The enemies' own drops are 1.0's only while the event dispatcher's hook is in
  (without it their scripts still award them).
- **Shops:** the game lists a shop row while its purchase count (eight event flags from `eventFlag`) is below
  `sellQuantity`, and always when `eventFlag` is -1 (PTDE 0xC52D52). The rows final added are given
  `sellQuantity` 0 and a flag to count, which hides them. The Giant Blacksmith's 6204-6208 take 1.0's lineup back.
- **The maps' layout** (rules version 3): the MSB loader's one call (PTDE 0xD257A3, Remastered 0x51DA3C) goes
  through ours, which writes 1.0's values into the file's bytes before the game copies them, so a map takes them at
  its next load (a rest keeps them; a switch applies at the next load of that map). A value is written only where
  the file holds final's; one holding neither is another mod's and is left (and named in the log).
  - The Lost Izalith and Demon Ruins demons back in their 1.0 places (14 parts in m14_01, 6 of them with their
    collision), the Burg bridge's five soldiers (m10_01), the Four Kings every 30 s (m16_00's generator), the two
    Crystal Cave hints hidden again (m17_00).

**Tested 2026-12-16** on three PCs (this PC PTDE host, 6700k PTDE, 5600x3d Remastered):
- The event rules ran in both games: on load the Firelink and Hellkite rules, in Darkroot the Forest Hunters.
- A PTDE guest with its own setting off joined a 1.0 host, took its rules and was told.
- A 3.7.0 game knocked on a 1.0 host and was turned away; the host was told it needs to update.
- A Remastered guest took a PTDE host's 1.0 rules, with the event rules running through Prepare to Co-op's hook.
- With a 3.7.0 guest in, the host switched 1.0 on: the world stayed final and the host was told who it waits
  for. When the guest left, the world went to 1.0 and the Remastered guest was told within 0.2 s. The host
  switched off and on again; the guest followed and was told each time.
- Found and fixed: the host's own game applied 1.0 for one upkeep pass (about 80 ms) when switched on with an
  older guest in.

- Ground drops (12-16): the Burg's Black Knight, killed alone, left its lot on the ground (picked up); killed in a
  session, the host got it in the inventory and the guest's own game rolled it 12 s later, as for any drop.
- The maps' layout: the Lost Izalith demons stood at their 1.0 places (read from the game), and the Burg's bridge
  soldiers moved on PTDE alone, as a PTDE guest and as a Remastered guest (both with their own setting off).

**Phase 3 (scripts)**, built 2026-12-16 (rules version 4; FPS Unlock d858274 onwards, Prepare to Co-op d692da4
onwards):
- **AI scripts:** Gwyn (45 instruction words), the Four Kings (18), Seath's first encounter (1) and the Sen's
  Fortress firebomb giant (80). A hook at luaL_loadbuffer's entry (PTDE 0x65CB30, Remastered 0xDCAEA0) hands the
  game a patched copy of each of these chunks; the game's own bytes are never written, and an area's AI takes them
  at its next load. Every final word is checked first. The first time, the game's own loader loads our copy once on
  the Lua state at hand and the result is taken off its stack again: a copy it refused would never be handed over
  (the final script would run). A one-time self-test does the same with the first chunk of the game's that comes
  by, so the log shows the hook works in that game before a script of ours is needed.
- **The firebomb giant** aims at its target again: its 1.0 script, its animations' own bombs (BehaviorParam
  228600200/210/220) and the ten lane events of m15_00's event 0 left out. The three follow the script the game last
  loaded, so a switch inside Sen's Fortress never throws twice (or never).
- **Talk scripts:** Oswald's absolution 2000 souls a level, Solaire and the Sunlight Altar asking for more than 50
  Sunlight Medals, Vamos without Purchase Item (his menu list loses that command and counts 7). The talk script
  register's call (PTDE 0xFB829E, Remastered 0x5AA175) goes through ours, which writes the 1.0 bytes in the resident
  project (or the final ones back) after the game has made it. From rules version 6 the talk scripts already loaded
  switch with the rules too: the mod finds each by name in the game's EzState repository and writes the same bytes,
  so a switch shows at the next talk. The game reads the project at every step, and the menu a talk has already
  built keeps its list until it closes.

**Tested 2026-12-16:**
- PTDE alone: all four AI scripts were taken by the game's loader (Sen's Fortress, New Londo, the Duke's Archives,
  the Kiln); the giant's script loaded before event 0, which then left out all ten lane events. The three talk
  scripts loaded with the Burg; Vamos's with the Catacombs (his list matched and counts 7; his menu itself was not
  opened in the test).
- In a session in Sen's Fortress (PTDE host, PTDE and Remastered guests, their own setting off): both guests took
  the rules and wrote the three talk scripts' 1.0 bytes. Remastered's hook self-test: the game's goal_list (22794
  bytes) came through and the test load was taken. (The guests arrive at the host's last bonfire, the Burg's, so
  their games did not load the giant's script there.)

**Phase 4 (the player's actions)**, built 2026-12-16 (rules version 5; FPS Unlock 6a241b0 onwards, Prepare to
Co-op ac1c9f0 onwards). These live in the player's animation events (c0000.anibnd's TAE), which the game loads once
at the title screen and keeps. The mod finds them by name in the game's resource lists and writes into them;
nothing on disk changes. Two items since rules version 7, each all or nothing, both switched live:
- **Greatswords' two-handed R1** (89 places) and **great axes' two-handed R1** (56): 1.0's event times.

Rules version 6 also had the missed parry (1 place: the base parry's right-hand attack cancel at 15), kept final
since rules version 7. Rules version 5 also had the guard (26 places in the state machine, 394 animation flag words) and walking while
casting (27 places in the state machine); both are kept final since 12-16, and the mod no longer writes the
player's state machine.

Every place is checked first: one holding neither the final nor the 1.0 value is another mod's, and its item is
left alone (named in the log once). Writes are whole aligned words. The `v100` command's line shows each item's
state.

**Tested 2026-12-16 (rules version 5, five items):**
- PTDE: at the title screen all five went to 1.0; in game the four switch live both ways, walking while casting at
  the next load, the values read back from the game each time.
- Remastered: the same, through its own resource lists (switched off in Darkroot, walking while casting at the
  quit to the title screen, on again at the title screen).
- Under 1.0 in both games: guard thrust, cast and roll from the guard, a cast or roll pressed while raising it,
  weapon switches idle and in the guard. Nothing stuck.
- The parry (PTDE, a shield, the parry pressed while raising the guard and while holding it): under final it
  parries at once both times; under 1.0 it does not parry while the guard is up, and the parry comes out when the
  guard is lowered. This is the 1.06 note's "You can now parry while blocking". The other differences of the
  stricter guard are in presses buffered during other actions; these were not checked one by one.
- The missed parry: a parry with that shield (its animation is 5100 plus the shield's category) went to the held
  attack after about 680 ms under both rules; the restored event is in animation 110, which this parry does not
  play, so the item was not seen at work in play (its value is read back from the game).
- Walking while casting (Homing Soulmass): 1.0's second half runs on the upper body, but the player stays held
  for the same time as in final. The hold ends at frame 41 of the cast's animation (6400), where its own flags 7
  and 89 end, and those are the same in 1.0's animation. So in these games the item changes the legs' pose during
  the cast, not the walking; whether the PS3 game let the legs walk there cannot be checked here.
- Three PCs (this PC's PTDE host, the 6700k's PTDE and the 5600x3d's Remastered as guests, their own setting off):
  each guest took the four live items while joining and walking while casting 2.5 s later, during the join's
  load, and was told the world's rules. The host switched off and on again: both guests followed within 1.3 s
  and were told each time. A guest of rules version 4 (the phase 3 build) was turned away as another version, and
  the host was told it needs to update.

**Rules version 6**, built 2026-12-16 (FPS Unlock a09b126, Prepare to Co-op ce93ac0 onwards): the decisions of
12-16 (Homing Soulmass, walking while casting and the guard final; Grant's attack; 1.0's shops but Oswald's
Indictment; the Chaos Servant door's message) and talk scripts that switch while loaded. A game of rules version 5
is another version for the handshake.

**Tested 2026-12-16:**
- PTDE and Remastered alone, switched both ways in game: the table's 3278 values, the three phase 4 items, and the
  loaded talk scripts (Oswald's and the two Sunlight ones in the Burg, Vamos's in the Catacombs) each time, read
  back from the game.
- Vamos (Remastered): under final his menu has Purchase Item; switched to 1.0 while his menu was open, that menu
  kept its list; at the next talk it had no Purchase Item, and after switching back it had it again. No load in
  between.
- The male merchant's shop (PTDE): a switch with the shop open shows when the tab is entered again (the Bottomless
  Box came and went with the rules); closing and reopening the shop shows the current rules. A purchase is kept
  across switches both ways: the Residence Key bought under 1.0 and the Bottomless Box bought under final stayed
  sold under either rules. Purchases are counted in event flags in the save, which the rules never touch, and the
  bought items are in the inventory.

**Rules version 7**, built 2026-12-16: the missed parry kept final too (phase 4 is the two R1 items).

**Tested 2026-12-16 (rules version 7, three PCs: this PC's PTDE host, the 6700k's PTDE and the 5600x3d's
Remastered).** The aim was the map scripts where the two games differ, and the rules in play rather than in memory:
- Sen's Fortress: every game loaded the giant's 1.0 script, the Remastered guest's too, and event 0 left out all ten
  lane events in all three, Remastered's included (its m15_00 event 0 has more lines). The roof giant was run by
  the Remastered guest's game; with 1.0's script its bombs reached the PTDE host outside every lane and killed it.
- Darkroot: the Forest Hunters rule ran in the Remastered guest's game.
- The host switched off and on in the session: both guests followed and were told each time. The table's "3
  already so" are the giant's three values, which follow the loaded script until Sen's Fortress loads again.
- The Chaos Servant door, with Lost Izalith loaded under 1.0 and the host not in the covenant: "Locked by some
  contraption" from both sides, for the host (PTDE) and for the Remastered guest, and the door stayed shut.
- Found: an event already waiting keeps the rules it started with. The game runs an event's conditions once per run
  and keeps them while it waits, so a live switch reaches an event rule when that event starts again, at the next
  load of its map. The guests had loaded Lost Izalith under final; after the host switched to 1.0, the Remastered
  guest's waiting door event still opened the door from the near side, and the door's flag reached the host's
  world. The rules on such waiting lines: the Chaos Servant door's two events, the Hellkite's two and Firelink's
  bonfire (its wait for Anastacia's prayer, under 1.0 for her event 11020558). Rules on a line an event runs as it starts take a switch at the map's next
  load in any case: event 0's (the giant's lanes, the Forest Hunters, the two bonfires' load lines) and the Painted
  World dragon's first line. The Painted World exit's rule is on the line run at the exit, so it takes the rules of
  that moment.
- The Painted World exit, as host in both games (a 6700k PTDE guest in the Remastered host's world, on its 1.0
  rules from the join): the cutscene took the host to Anor Londo, the rule was logged at line 15, and after a death
  there both hosts came back in front of the painting (271.2, 96, 316), 1.0's point.
- The Abyss: the host loaded m16_00 with 1.0's layout and the Four Kings' and Gwyn's 1.0 scripts. The fight was not
  reached: the landing kills without the Covenant of Artorias equipped, and an effect given for the test wears off
  before the landing.

**Rules version 8**, built 2026-12-16 (FPS Unlock e768090 and d9d3825, Prepare to Co-op c220e73): a live switch
restarts the five events that wait behind a rule's conditions, while they wait there:
- **Which events:** the Chaos Servant door's two (11410340, 11410341), the Hellkite's two (11015302, 11015303) and
  Firelink's bonfire (11020105). The table (RESTARTS, from both games' scripts) holds the line each one stands at
  while it waits under the final rules and under the 1.0 rules (the 1.0 rules move the door's MAIN condition from
  line 10 to line 9, so under 1.0 it stands at line 10, not 11). A switch restarts an event only if it stands at the
  line of the rules it started under; one that stands anywhere else (it has gone past its wait or has not reached
  it) is left as it is. Running the lines before the wait again changes nothing, so a restart there only reads the
  conditions again: the Hellkite does not start over, and nothing already done is undone. Firelink's bonfire, whose
  first lines enable a treasure (line 6), is followed from its start and left alone once that line has run.
- **When:** on the events' frame, before any event's step (PTDE: the game step's call of 0xF9EA20 at 0xD78E43;
  Remastered: the events' frame's call of the update 0x7CAC90 at 0x7CC380). The first design ran from an event's
  step and never saw a waiting event, which does not step.
- **How:** the three calls of the game's own Set Event State with restart (PTDE 0xF9D9A0, Remastered 0x7CB090) on
  the event itself: its finish with restart (vtable +0x14 / +0x28), its iterator, and the step to its first line.
  The finish marks the event done even on a restart (the flag "event id + slot", PTDE 0xBBEEB0, Remastered inline
  at 0x7D42CC); the game's own restarts use it, but here it opened the Chaos Servant door (the restarted event read
  its own flag at line 0 and reproduced the open door) and Prepare to Co-op would share the end with the others.
  The finish skips the mark for an event whose slot is below 0, so the slot reads -1 for the finish's length. On
  Remastered the call goes through Prepare to Co-op's detour on the finish, as the game's own restart does.

**Tested 2026-12-16 (rules version 8):**
- This PC's PTDE alone in Lost Izalith: final to 1.0 to final, both door events restarted each way, the flag
  stayed off; under 1.0 "Locked by some contraption" from both sides, under final the near side opened the door.
- The 6700k's PTDE in the Burg: both Hellkite events restarted each way and took their 1.0 lines (3, 13, 16); the
  flags 11015302 and 11015303 stayed off. The 5600x3d's Remastered the same once the restart went through the
  detour (the first build refused it: "not the game's event class or routines").
- Three PCs in one session (this PC's PTDE host in Lost Izalith, the 6700k's PTDE and the 5600x3d's Remastered as
  guests): each switch of the host's restarted the waiting events in all three games within 1.5 s (the guests'
  Hellkite events in the Burg; then, with everyone in Lost Izalith, the door events both ways), and no flag came on.
  Under 1.0 the PTDE guest got "Locked by some contraption" from the side that opens under final; after the switch
  back the Remastered guest opened the door from there, and its flag reached the host and the other guest.
