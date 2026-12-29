// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// Remastered: the first start of the co-op on a Steam account. There is no co-op save yet: a box asks whether it begins as a copy
// of the normal save or of Seamless Co-op's (src/shared/saveimport.h, importbox.h). Prepare to Die Edition has no such question.
//
// When: right after the game's SteamAPI_Init (steam::when_started), on the game's main thread, which waits meanwhile. Steam has
// said whose account it is; the game has no window yet, and it names its save file later on that same thread (coop.cpp,
// on_save_format), so it cannot have opened it. The FPS Unlock's wait for the game's window stands still (asking).

namespace coop::firststart {

// Looks, asks if there is anything to ask, and copies. `test_answer`: TestImport (config.h).
void ask(const char* save_extension, const char* test_answer);

// The question stands (DsrExtension::holds_start).
bool asking();

}  // namespace coop::firststart
