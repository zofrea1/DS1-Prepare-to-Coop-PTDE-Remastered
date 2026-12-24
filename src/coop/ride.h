// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

#include <cstdint>

// Players standing on moving map objects (a lift, a turning bridge): each game shows the others' characters on its own
// copy of the object (ride.cpp).

namespace coop::ride {

// The map object our own character stands on now: its entity id and the collision part (the game's own index), or
// false when it stands on none (or on one without an entity id).
bool own(int32_t* entity, int32_t* part);

// A player said which object their character stands on (kRide; entity 0: none any more): their updates are placed on
// our copy of it, the other edition's players' too (the parts are the same in both).
void heard(uint64_t from, int32_t entity, int32_t part, const char* name);
// That player is gone from the session.
void forget(uint64_t from);
// Forgets every player for whom `present` answers false.
void keep(bool (*present)(uint64_t id));
// True while a player has named an object, so the session passes on their character here (set_character).
bool wants(uint64_t from);
// That player's character in our world now (0: none), each frame while wants(from).
void set_character(uint64_t from, uint32_t chr);

// An update was taken for a character's network manipulator (netrate's pop, game thread): `sample` is the
// manipulator's sample, `cover` the time the character is to take to reach it.
void on_update(uint32_t sample, uint32_t manip, double cover);

// Each frame (game thread): the lines on how far each rider's character is drawn from their spot.
void tick();

// Each frame (game thread), in a session or not: Anor Londo's turning lift, whose stairs a block of its moving collision
// closes while it turns (ride.cpp).
void lift_tick();
void set_lift_cut(bool on);                                      // the test command "liftwall 0|1"
void climb(float angle, float radius, float height, int ms);     // the test command "liftclimb"

// RideSync (hidden test key, on by default): off leaves the updates as the game sent them and only measures.
void set_enabled(bool on);
bool enabled();

}  // namespace coop::ride
