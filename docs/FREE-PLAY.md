# Free play

Design notes for the free play world of Prepare to Co-op 3.1.0 (2026-12-06/07). The first part is the brainstorm:
what was asked, what was added, and why. The second part is the rules as built. The last part lists the edge cases
and what is still open. Nothing here has been run in the game yet: this version is the design and its code, and
testing is a task of its own.

## What it is

One shared world that anyone can drop into without a password. It holds as many players as the mod can (64), its
rules are fixed, invaders come and go freely, and nothing that happens there is saved: when you go back to the
title screen your character and your world are exactly as they were when you went in. It is a play space, a
meeting place and a PvP ground, and you never quite know what you will find in it.

## The brainstorm

### The user's design

- No password = free play. The world always has the maximum player limit.
- Pre-set rules that nobody can change: invasions on with no limits, group invasions without a cap, scaling at the
  defaults.
- Only ever one of these worlds. Joining looks for it; if nobody hosts one, the player is asked whether to create
  it, and the world they create ignores their own host settings.
- Nothing is saved, for the host or the guests. The world starts from the creator's world state.
- A world that exists without a player hosting it would be nice, but is probably out of reach.
- It does not need to be careful. It needs to be fun.

### What was added, and why

1. **The vault (how "nothing is saved" is done).** The game's save logic is left alone. While free play is on, the
   game's file calls for the save file are pointed at a scratch copy next to it. The real save file is not opened
   for writing at all, so a crash, a power cut or Alt+F4 in free play leaves it as it was. Changing what the game
   saves would have been a rule per kind of progress (souls, items, flags, bonfires, covenants, NPC states), each
   one a place to get it wrong; the file-level rule has no such list.
2. **Free play ends at the title screen, and only there.** After a visit the game's memory holds the free play
   character and world. The one clean way back is the game's own: load the save. So leaving free play is a return
   to the title screen, and Continue loads the save the vault protected. Everything else follows from this.
3. **Host succession instead of a server.** A world with no player hosting it would need a dedicated game process
   somewhere; the game cannot run its world without a character in it. Instead the world is handed on: when its
   host leaves, the guests go to their own worlds for a moment and gather again in a new free play world, which
   one of them opens automatically. The world's contents change with its host (it is the new host's world now);
   the gathering continues. To the players it is a loading screen and a line of text.
4. **One world, kept to one.** Free play worlds are told apart by age. A search joins the oldest one with room. If
   two exist (two players created at the same moment, or a succession raced), the younger one closes and its
   players move to the older. A second world stays only while the first is full.
5. **Every player travels on their own.** In a normal session the host's bonfire warp, a Homeward Bone or the
   Darksign moves the whole party, and travel waits while an invader is present. With 64 strangers and invaders
   always around, that would be a griefing tool and a permanent lock. In free play each player's warp, bone,
   miracle and Darksign is their own.
6. **Duels by consent.** Invaders are hostile to everyone as always. Between the co-op players, the Ominous Tome
   becomes each player's own switch: use it to raise your hand for a duel, and you can fight exactly those who
   raised theirs. Nobody can be attacked by another co-op player without having opted in.
7. **The network rate steps down as the world fills.** Every game sends its player to every other game, so the
   traffic grows with the square of the player count. The free play host lowers the rate from 60 a second to 30,
   20 and 15 as the world passes 8, 16 and 32 players.
8. **Room for 64 by default.** A game's player capacity is fixed when it starts, and a session can only hold what
   its smallest member can. So `FreePlay = true` (the default until 3.8.0) makes every game start with room for 64. The
   player's own worlds still obey `MaxPlayers`.

### Ideas not built (candidates for a refinement round)

- Rests that reset only the area around the player who rested. Today a rest resets the world for everyone, as in
  any session.
- A marker over duelists (a nameplate tag or a phantom colour). Today a line says who raised or lowered their hand.
- Joining a free play world in the middle of a boss fight (today the join waits and retries, as in any session).
- A free play census line on the title screen ("Free play: 12 players").
- Arena rules: kill counters, a duel announcer, a designated duelling area.
- A weekly world rule (enemy scaling, a curse) chosen by the calendar so every player's game agrees on it.
- Passing the old world's contents on to the next host (the event flags could be sent as they are to guests).

## The rules as built

### Getting in

- `FreePlay = true` in `[PrepareToCoop]` (the default until 3.8.0) and an empty `Password`: the Pilgrim's Lantern and the Hearth Bell
  (and Ctrl+F1 / Ctrl+F2) both mean "free play". With a password set they work as before. With
  `FreePlay = false` an empty password works as it did up to 3.0.0.
- Either of them searches for the free play world and joins the oldest one with room.
- None open (or all full): "No free play world is open. Use it again to open one." The next use within 60
  seconds asks yes or no, and yes opens the world. From 3.8.0 the lines after it say which other worlds are open: a
  Steam friend's, open worlds and worlds with a password.
- The world is busy (boss fight, host between maps): the join is tried again every few seconds for up to 90
  seconds.

### The world

| Rule | Free play |
| --- | --- |
| Players | 64 (the host and everyone else together) |
| Invaders | always allowed, no cooldown, no level limit, as many as fit |
| Group invasions into it | any size that fits |
| Blades of the Darkmoon | up to 4 at once |
| Enemy and boss scaling | the defaults (100/0/50 and 175/0/50), scaled by vicinity |
| Crimson Blossoms, Bloody Marys, shared drops, invasion rewards | on (the defaults) |
| Boss fogs during invasions | open |
| Dried Fingers | never in effect; an invader's search weighs this world 0.5 (`kFreePlayShelter`), as a Way of White host's |
| Item discovery | +300 (`kBonusFree`), whatever `InvasionDiscoveryBonus` says |
| Cursed Pendant | always in effect (`free_curse`: the host's curse for as long as the world is open) |
| Network rate | 60 a second up to 8 players, 30 to 16, 20 to 32, 15 above |
| Cross-play | as always: both editions share the world |

The host's own settings are put away while the world is open and come back afterwards. The settings page cannot
change the world's rules.

### In the world

- Bonfire warps, the Homeward Bone, the Homeward miracle and the Darksign take only the player who used them (the
  bone and the Darksign at their usual cost, to that player alone).
- A rest resets the world for everyone, as in any session.
- The Ominous Tome is each co-op player's duel switch. Two players who both switched it on can hurt and lock on to
  each other. Everyone sees a line when a player raises or lowers their hand.
- The Cursed Pendant, the Dried Fingers, the Baleful Eye Orb (the host's group invasion included), the Eye of Death
  and the covenants' orbs and summons are not available to the players in free play. (The Eye of Death's curse and
  its price, a world that must stay open, are kept outside the save file and would outlast free play.)
- The map events whose cutscene moves the party to another map (the Asylum's crow and the like) still move
  everyone, as in any session: only travel by bonfire, bone, miracle and Darksign is each player's own.
- Steam achievements are not unlocked in free play.
- Invaders, groups of invaders and blades of the Darkmoon who come from outside are visitors: they are not in
  free play, and their games save as in any invasion. Only the players who joined or opened the world are.

### Getting out

- The Vesper Crystal (or Ctrl+F3) leaves free play: out of the world, then to the title screen. Quit Game does
  the same in one step. At the title screen the vault is put away and Continue loads the real save.
- The host leaving does not end the world for the others: they are sent home for a moment and gather in the next
  world (succession, below). The host does not have to wait three minutes for an invader to go.
- A player whose world closed under them is "between worlds": still in free play, nothing saved, looking for the
  next world. The Vesper Crystal takes them to the title screen from there too.

### Succession

When the host leaves or is lost, every co-op guest:

1. goes home (their own world as their game holds it, free play state and all),
2. searches for a free play world every few seconds, joining one as soon as it is found,
3. opens one themselves when none is found by their turn. The turn is by Steam id: the lowest of the players who
   were in the world goes first, each next one eight seconds later (from the seventh on they share the last turn).
   The turns count from the moment the players left the world, not from each one's arrival home, so a slow load
   does not make two worlds: a player who comes home after their turn looks first, and joins what is there.

The host who opened the newer of two free play worlds closes it once the older one has room for all of its
players, and everyone moves over the same way. The host looks every 30 seconds, and moves only when two looks in a
row found the same older world with its host alive in between.

**A world's lobby outlives its host.** Steam keeps a lobby, with everything it says, for as long as one player is
in it, and hands it to one of them. Three things keep a dead world from being taken for a live one:

- A host who leaves (the Vesper Crystal, Quit Game, a merge) takes the free play marks off the lobby first, so no search
  finds it.
- A host whose game crashed cannot. A player who enters such a lobby sees that its owner is not the host it names,
  passes it over from then on, and counts it as no world (so the next one can be opened).
- Every host counts up a number in its lobby every ten seconds (`ptdesc_beat`). The merge moves only to a world
  whose number moved between two looks.

### Testing without meeting players

The hidden INI key `FreePlayRealm = <word>` gives the games that share the word a free play of their own, which no
other game's search finds. A test machine (remote control on) opens no free play world without one: it would turn
every real player away at its door while their searches kept finding it.

### The vault

- Armed when a player's join is accepted or when they open the world. Put away only at the title screen.
- While armed: every open of the save file that could write it, and every rename or delete of it, goes to
  `DRAKS0005.<ext>.freeplay` in the same folder (made as a copy of the save at the first such open). Reads go to
  the real file.
- At the first redirected write the real file's size, time and hash are noted and a copy is kept as
  `DRAKS0005.<ext>.before-freeplay`. At the title screen the real file is checked against them. If it changed
  (which the vault exists to prevent), the changed file is set aside as `.freeplay-changed` and the copy is put
  back.
- The scratch copy is deleted at the title screen, and a stale one at the next start.
- If the file hooks cannot be installed, free play is refused with a line saying so.

## Edge cases

| Case | What happens |
| --- | --- |
| Crash, Alt+F4, power cut in free play | The real save was never written. The scratch file is deleted at the next start. |
| Quit Game in free play | The game's save on the way out goes to the scratch file; the title screen puts the vault away. |
| Host quits, crashes or loses the connection | Succession. The dead world's lobby is hidden by a host who quits, and recognised by its owner when the host crashed. |
| The host's lobby is lost and made anew (Steam reconnect) | The world keeps its birth time, so it stays the oldest. |
| Only a free play world of another protocol version is open | It is not ours: the search counts it as none, and our version opens its own. |
| A join is called off (Vesper Crystal during the search) | Not tried again. |
| The world we opened as successor fails to open | Tried again after 30 seconds, searching meanwhile. |
| Two players create at the same moment | Both worlds exist for up to half a minute; the younger closes. |
| The world is full | The search treats it as absent: the player may open a second one, which merges back when there is room. |
| A player with `FreePlay = false` or an older version | Has no room for 64, so cannot join; their passwordless joins never see the free play world (its key is its own). As an invader they are told the world is full. |
| An older invader caps the room | Not possible: the free play world refuses any game without room for 64. |
| The player sets a password on the settings page while in free play | Takes effect after the title screen, like every setting changed during a session. |
| A join is accepted and then fails | The vault is armed already, so the player is between worlds and the join is tried again. |
| The title screen does not come after the Vesper Crystal | After 25 seconds a line asks the player to choose Quit Game. Nothing is saved meanwhile. |
| The load menu shows free play numbers for the character at the title screen | Possible (the game keeps its slot summary in memory). Loading the character shows the real ones; the next save corrects the summary. To be checked in testing. |
| The save file changed while the vault was armed | Set aside and the copy put back (see the vault). |
| Death in free play | As in any session: each player respawns at their own bonfire there. |
| A boss dies | Its souls and drops go out as in any session, and stay in free play. |

## Open questions for the next round

- `FreePlay = true` gives every game room for 64 at start (56 MB more network heap on Prepare to Die Edition).
  Measured idle cost was nil on 2026-11-24, but it is a change to every player's default.
- No password now means free play. A passwordless private world (found by other passwordless players) is gone
  unless `FreePlay = false`.
- Rest for everyone, and joins closed during boss fights, are kept from normal sessions. Both may want their own
  free play rule once 20 players are in one world.
- Whether outside invaders should be "in free play" too (today they keep what they win).
- Protocol: no bump. The duel switch rides in a spare bit of each player's status, and the free play world is
  told by its lobby.
