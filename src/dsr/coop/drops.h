// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The drops a world gives once. Some enemies never come back once they are dead: the Black Knights, the crystal
// lizards, the Titanite Demons, the mimics, Havel, the bosses. Their map scripts mark them gone with a flag, and on
// every later load the enemy is removed without a drop. In a session each game rolls its own drops, from its own
// copy of the enemy: a script's award goes straight into the inventory, the enemy's own lot drops on the floor
// where it dies. A player whose game did not see the death (loading, or in a map their game has not loaded) or
// whose character was down at that moment (the floor drop needs a living player; a fallen boss fighter spectates)
// never got their roll, and the enemy is gone for good.
//
// Every game of a session already learns of the death: its flag is shared (the host passes a guest's on). When
// such a flag turns on, this game checks a few seconds later whether it got the drop itself; if not, and the enemy
// is not standing in our game, it rolls the lot as the game does (our own luck, our own one-time item flags) and
// puts what it draws in the inventory. In a session the floor drops of these enemies go into the inventory too,
// so no reload (a death, a team wipe, a trip home) can take one off the floor before it is picked up.
//
// An NPC's gift works the same way: the talk script turns a shared flag on and a common event in every game awards
// the gift, wherever its player is; a game that was loading at that moment gets its roll from here.

#include <string>
#include <vector>

namespace coop::drops {

// OneTimeDrops (3.8.0), each player's own: what the mod does for these drops in a session with others in the world.
// Inventory (the default, as before): an enemy's floor drop goes into the inventory as it dies, and a drop our game
// missed is rolled and given. Floor: the floor drop falls where the enemy dies, as the game drops it, to be picked
// up (a load before then takes it, as in the game); a drop our game missed is still given. Off: the mod gives
// nothing, not even a missed enemy's drop, a boss's rewards or an NPC's gift; our game's own drops only. In every
// mode an enemy that died before drops nothing again (the game's own rule: a one-time drop comes once).
enum class Mode { Inventory = 0, Floor = 1, Off = 2 };
Mode mode_from(const char* ini_value);  // "inventory" (and anything unknown), "floor", "off" (or "false")
const char* mode_name(Mode m);         // the INI's word
// Any thread (the settings page's); the game thread takes it at its next tick.
void set_mode(Mode m);

// The floor drop hook (0xE806BD). False when this build does not match.
bool install();
// A flag that marks a one-time drop's enemy gone (or a boss's rewards due).
bool watched(int flag);
// Such a flag changed in our game: set by our own scripts or by another player's (the session's shared flags).
void flag_changed(int flag, bool on);
// Many flags were written at once (the host's world state or map flags taken in): what the poll reads next is a new
// baseline, not changes.
void flags_rewritten();
// A map script is about to award an item lot in our game (Award Items, Award Item Lot). `event`/`slot`: the map
// event running it (0 outside one). False: this drop was given already (by us); the award is skipped.
bool allow_award(int lot, int event, int slot);
// Before an award of Oscar's gift: a player who has an Estus Flask gets no second one (see drops.cpp).
void keep_one_estus(int lot);
// Free play begins (true; the save is protected from here on) or ends at the title screen (false): what is still owed
// to the real character is put aside meanwhile, and free play's own records are forgotten (3.8.0). Game thread.
void free_play(bool begins);
// Per frame, game thread: the drops our game missed, rolled and given once the player can take them.
void tick();
// Rolls an item lot for us and puts what it draws in the inventory, shown in the game's item-get window as the
// drops are (a covenant's own reward lot, session.cpp). The names of what came; what did not fit is lost (logged).
// Call when the player can take items (in the world, standing).
std::vector<std::wstring> award_lot(int lot);

}  // namespace coop::drops
