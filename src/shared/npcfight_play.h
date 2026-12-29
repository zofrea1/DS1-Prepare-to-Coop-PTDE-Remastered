// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The Black Eye Orb with others in the session: the invasion of Knight Lautrec's world happens in the shared world. Who
// takes part and how it ends is npcfight.h's; here is what the rest of the mod asks and does. Both editions' npcfight.h
// include this, and both npcfight.cpp the code of it (npcfight_play.inc).

#include "npcfight.h"
#include "protocol.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace coop::npcfight {

constexpr int kOrb = 115;  // the Black Eye Orb

// What session.cpp says to the player.
enum class Line {
    Begins,       // `name` invades (empty: we do)
    Won, Lost, Off,
    Invader, Boss, NotHere, Old, Stale, Travel, Already,  // why it does not begin (No); Old: whose game
    NoAnswer,     // the host's game said nothing
};

struct Mate {
    uint64_t id = 0;
    std::wstring name;
    bool knows = false;  // their game knows this fight (kCapNpcFight)
    bool stale = false;  // ... and must load Anor Londo again first (kCapNpcFightStale)
};
// The session as session.cpp has it now.
struct Session {
    bool on = false;    // we host, or are a co-op guest in the host's world (never free play)
    bool host = false;
    uint64_t self = 0, host_id = 0;
    std::vector<Mate> mates;   // the other co-op players
    No hold = No::None;        // the host: why no fight can begin now
};

// Each frame (game thread). `send`: a message to one player, 0 to every co-op player. `say`: a line for our player.
void tick(const Session& s, void (*send)(protocol::NpcFightMsg& m, uint64_t to), void (*say)(Line line, const std::wstring& name));
void told(uint64_t from, const protocol::NpcFightMsg& m);

// The orb was used in a session: the fight begins here, or the host is asked. False: not in a session of that kind, the
// game's own way goes on.
bool use_orb();

bool on();             // the fight goes on in this session
bool in();             // our player takes part in it, standing or fallen: a boss fight of ours
bool stale();          // only a load of the map makes a new try here
bool our_death();      // the death our player lies in came in it: it costs nothing
bool lost_with_us();   // ... and it was lost
// The flag getter's answer: 0 the game's own, 1 on, 2 off. `event_test`: a map event's condition asks.
int flag_answer(int id, bool event_test);
// The flag setter: true when this write is not to happen (`event`: the map event that makes it, 0 none).
bool keeps_flag(int id, bool on, int event);
// An event of the fight, whose runs stay in the game that made them.
bool own_event(int event);
// The marks that the two events which make the fight have ended (their own numbers as flags): nobody reads them, and they
// are taken off again when it is over.
bool leaves_no_end(int event);
// "Multiplayer state: host" for event `event` in a guest's game: false for the reward of a win that was not won here.
bool may_be_paid(int event);
// The three characters of the fight: scaled as bosses while it goes on.
const int* characters(int* count);

// Diagnostics (stress.cpp):
//   npcfight             the state
//   npcfight orb         as if the orb were used here (whatever we hold, wherever we stand)
//   npcfight hurt N      his health to N here (0: dead)
bool command(const char* line, char* reply, size_t size);

}  // namespace coop::npcfight
