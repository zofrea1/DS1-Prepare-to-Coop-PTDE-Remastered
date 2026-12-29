// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The lift between Quelaag's Domain and the Demon Ruins (object 1411400, event 11410400 of m14_01), which works once the
// Centipede Demon is dead. One player's game moves it for everybody (rules.cpp, "one game moves the Demon Ruins lift"); this file
// says when that game answers a player.
//
// The map's script sends the lift to whoever comes within 50 m of the end it is not at (1412400 around the top, 1412401 around the
// bottom; the ends are 67 m apart) and lets it go with whoever stands on it (1412402 and 1412403, 0.5 m). For one player that is a
// lift that is there when they arrive. With one player near each end it never rested: it left as soon as nobody stood on its middle,
// also under the feet of somebody just stepping on, and the shaft is deep enough to kill (a player's report, 2026-12-28).
//  * While somebody is within those 50 m of the end where the lift stands, a call from the other end counts only for a player who
//    stands there, close to the shaft, and only once whoever stands close to the lift has had a moment to step on.
//  * A game far from the lift may pass the script's waits for the animations at once: its copy is ready for the next call while the
//    lift is still on its way in the games near by. No call before the trip's time is over and everybody has been off the lift.
// Alone, and whenever nobody is near the lift's own end, the script's rule stands as it is.
//
// The log of 2026-12-14 (3.7.0) showed another fault: a game that does not move the lift keeps a call it cannot take yet, and it kept
// every other message of the lift's event too. One of those, from the end of a trip, was taken for the start of the next one: it
// turned the flag that says where the lift stands, and from then on the lift was at the other end in that game. Only a run from the
// script's wait for a call is one (call_run).
//
// The top stands in Quelaag's Domain (m14_00): a player there may still name that map as theirs (at_top).
//
// No game code: tests/ruinslift_test.cpp plays it.

#include <cstdint>

namespace coop::ruinslift {

constexpr int kEvent = 11410400;
constexpr int kFlag = 11410401;             // on: it stands at the bottom, or is on its way there
constexpr uint32_t kUpperMap = 0x0E000000;  // Quelaag's Domain, where its top is
constexpr uint32_t kCallWait = 16;          // the event's wait for a call (its line 15)
constexpr int kNearTop = 1412400, kNearBottom = 1412401, kOnAtTop = 1412402, kOnAtBottom = 1412403;

struct At {
    float x, y, z;
};
constexpr At kTop{122.7f, -251.6f, 125.8f}, kBottom{122.7f, -318.3f, 125.8f};
constexpr float kNear = 50.0f;    // the script's own call areas
constexpr float kAtShaft = 8.0f;  // who stands at their end: they want the lift, and may be about to step on
constexpr float kOnLift = 0.8f;   // the script's own middle of the lift, and a little

constexpr uint64_t kTripMs = 10000;  // measured in that log: 10.0 s from end to end
constexpr uint64_t kBoardMs = 5000;  // the moment to step on. (Up to 97d5c4e8 only for who stood within 4 m, and one of two players
                                    // who waited 4 to 8 m from their ends could not get on: it left 0.2 s after it came, 2026-12-29.)

inline bool within(const At& a, const At& b, float r) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z <= r * r;
}
inline bool anyone(const At* who, int n, const At& where, float r) {
    for (int i = 0; i < n; ++i) {
        if (within(who[i], where, r)) return true;
    }
    return false;
}

inline bool call_run(uint32_t wait) { return wait == kCallWait; }
inline bool at_top(uint32_t map, const At& at) { return (map & 0xFFFF0000u) == kUpperMap && within(at, kTop, kAtShaft); }

struct Lift {
    int flag = -1;       // the flag at the last look, -1 none yet
    uint64_t began = 0;  // the trip under way or the last one, 0 none seen
    bool empty = true;   // everybody has been off the lift since that trip
    uint64_t near_since = 0;  // somebody stands at the shaft of the resting lift since then, 0 nobody
};

// Every game looks, from its tick and before each answer: the flag turns as a trip begins. `who`: the living players.
inline void look(Lift* l, bool flag, const At* who, int n, uint64_t now) {
    if (l->flag < 0) {
        *l = Lift{};
        l->flag = flag ? 1 : 0;
    } else if (l->flag != (flag ? 1 : 0)) {
        *l = Lift{};
        l->flag = flag ? 1 : 0;
        l->began = now;
        l->empty = false;
    }
    if (l->began && now - l->began < kTripMs) return;
    if (!l->empty) l->empty = !anyone(who, n, kTop, kOnLift) && !anyone(who, n, kBottom, kOnLift);
    if (!l->empty || !anyone(who, n, flag ? kBottom : kTop, kAtShaft)) {
        l->near_since = 0;
    } else if (!l->near_since) {
        l->near_since = now;
    }
}

// Somebody is in this area of the script (the game's own test): does the lift answer?
inline bool answers(const Lift& l, int area, const At* who, int n, uint64_t now) {
    if (l.flag < 0) return true;
    if (!l.empty) return false;
    const bool to_top = area == kNearTop, to_bottom = area == kNearBottom;
    if (!to_top && !to_bottom) return true;       // whoever stands on it rides
    if (to_top != (l.flag == 1)) return true;     // it stands there: the script does not ask
    const At &here = to_top ? kBottom : kTop, &there = to_top ? kTop : kBottom;
    if (!anyone(who, n, here, kNear)) return true;
    if (!anyone(who, n, there, kAtShaft)) return false;
    return !l.near_since || now - l.near_since >= kBoardMs;
}

}  // namespace coop::ruinslift
