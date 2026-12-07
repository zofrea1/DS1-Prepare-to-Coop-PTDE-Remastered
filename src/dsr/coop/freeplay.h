// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// Free play's hold on the game (3.1.0, docs/FREE-PLAY.md): the vault that keeps the save file out of the game's reach
// while a player is in free play (src/shared/vault.h, hooked into the game's file calls here), and the game's own
// return to the title screen, which is where free play ends. The session's side (who is in free play, the world, its
// rules) is session.cpp's.

namespace coop::freeplay {

// Hooks the game's file calls for the vault. False (once, with a line in the log) when they are not where this build
// expects them: free play is then not offered.
bool install();
// The vault can be armed.
bool available();
// From here on nothing reaches the save file (`why` for the log). False when the vault is not available.
bool arm(const char* why);
bool armed();
// The vault is put away: the title screen, where the game loads the real save next. The log says what it held.
void disarm(const char* why);
// Every co-op tick: the vault's own lines, to the log.
void tick();
// Asks the game for its return to the title screen (the state its own ReturnMapSelect sets). False when the game has
// no such state now (no character loaded).
bool request_title();
// A return to the title screen is asked for and has not happened yet.
bool title_asked();

}  // namespace coop::freeplay
