// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// A parry counts for whoever makes it, also when another player's game runs the enemy (PTDE src/coop/parries.cpp tells
// the whole story; the rules of it are src/shared/parries.h).

#include "../../shared/parries.h"

#include <cstddef>
#include <cstdint>

namespace coop::parries {

bool install();
// Each frame (game thread). `active`: we are in a session as a co-op player and nothing loads. A parry of ours of an
// enemy that another game runs goes out by `send`. `chr_of`: a player's character here, 0 none.
void tick(bool active, void (*send)(uint16_t enemy, const Motion& motion), uintptr_t (*chr_of)(uint64_t player));
// Another co-op player's word (kParry). `name`: for the log.
void told(uint64_t from, const char* name, uint16_t enemy, const Motion& motion);

// Diagnostics (stress.cpp):
//   parries 0|1       the mend off or on
//   parry log 0|1     every parry seen here, and what the nearest enemy does
//   parry auto MS N   our player parries the next N blows of the nearest enemy (L2, MS milliseconds before each opens)
//   parry now         the nearest enemy is parried by us, as another player's word would do it
//   parry alone 0|1   all of it without a session (nobody is told)
bool command(const char* line, char* reply, size_t size);

}  // namespace coop::parries
