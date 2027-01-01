// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// May the game write where it keeps its saves? Both Dark Souls keep them in Documents, which Windows' "Controlled folder access"
// guards against every program it does not know: reading goes on, but no new file is made. The game tells its player of a damaged
// save then, or waits for ever at "Checking save data", and never why (a player's log of 2027-01-01: the save was read whole, and
// its copy refused with error 2, "file not found", in a folder that was there). So a file of no content is made and taken away
// again at the start. Nothing of a game.

#include <string>

namespace savewrite {

struct Verdict {
    bool ok = true;
    unsigned long error = 0;  // Windows' own number
    // Windows itself, or a program that guards the folder: for that, a path that is there is answered with "not found" or "denied".
    bool guarded = false;
    std::wstring folder;  // where it was tried: the save's own, or the nearest above it that is there
};

// `folder`: the game's save folder, which a new player does not have yet.
Verdict test(const std::wstring& folder);
// For the log: without the folder, which has the player's name in it.
std::string why(const Verdict& v);
// For the player, in the language of lang.h. `program`: the game's exe.
std::wstring message(const Verdict& v, const wchar_t* program);

}  // namespace savewrite
