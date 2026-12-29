// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The people who fight the players. A person of the maps (model c0000) is of the players' class (PlayerIns), not an
// EnemyIns, so whatever goes through the enemies misses them. Who of them is an enemy is read from the game's own data,
// the same in every game and in both editions: the teamType of the person's NpcParam row (+0x12F). 0 is the enemies'
// team: Havel in the watchtower, Ricard in Sen's Fortress, the hunters of Darkroot Garden, the crystal knight in the
// Duke's Archives, the Daughter of Chaos in Lost Izalith, the two knights of the dark Anor Londo, and the NPC invaders.
// 7 is a helper with a white sign, 2 a person one can talk to; those of 2 who fight all the same are named below.
// Not the team a person has at the moment (chr+0x74): the maps' scripts give the hunters theirs by the covenant of each
// game's own player, and somebody struck turns hostile in one game first. Two games of a session would then give the
// same person two strengths, and health goes between them as a number.

#include <cstdint>

namespace coop::foes {

// A person whom the game moves has a slot number of its own range (PlayerIns vt+0xA8, Remastered +0x160): never a
// player's character, here or from another game.
constexpr uint32_t kPersonSlot = 10000000;
constexpr uint32_t kPersonSlots = 40;
inline bool person_slot(uint32_t slot) { return slot >= kPersonSlot && slot - kPersonSlot < kPersonSlots; }

constexpr int kEnemyTeamType = 0;

// Knight Lautrec and his two companions in Anor Londo, with their fight of their own (npcfight.h). By the data they are
// people one can talk to; the orb's script turns them hostile.
constexpr int kLautrecsThree[] = {6302, 6490, 6500};
// The NPC invaders: Kirk (in the Depths and twice in the Demon Ruins), Jeremiah, Leeroy, Mildred. Type 0 as the others;
// named here because an enemy's strength would be too little for them.
constexpr int kInvaders[] = {6562, 6560, 6561, 6570, 6551, 6530};

// People who lost themselves, each an entity of its own beside the one players talked to: Oscar in the Undead Asylum,
// Logan and Reah in the Duke's Archives, Griggs in Sen's Fortress, Vince and Nico in the Tomb of the Giants, Laurentius
// in Blighttown, the Crestfallen Warrior in New Londo. Type 2 by the data, but the map's first event makes them hostile
// at every load, whatever the flags say, and none of them talks: enemies wherever they stand, in every game.
constexpr int kHollows[] = {6024, 6033, 6073, 6043, 6091, 6101, 6132, 6271};

template <int N>
constexpr bool among(const int (&list)[N], int entity) {
    for (int e : list) {
        if (e == entity) return true;
    }
    return false;
}
constexpr bool lautrecs(int entity) { return among(kLautrecsThree, entity); }
// Who is met as an invader, in our world or in his own: stronger with more players than an enemy and less than a boss, half
// way between the two settings (world.cpp).
constexpr bool duellist(int entity) { return lautrecs(entity) || among(kInvaders, entity); }

// `slot`: PlayerIns' slot number; `team_type`: the NpcParam row's, -1 when there is no row to read.
inline bool person_foe(uint32_t slot, int team_type, int entity) {
    return person_slot(slot) && (team_type == kEnemyTeamType || lautrecs(entity) || among(kInvaders, entity) ||
                                 among(kHollows, entity));
}

}  // namespace coop::foes
