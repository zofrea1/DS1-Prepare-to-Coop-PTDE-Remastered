// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// A character keeps a plain pointer to the map collision it stands on (its floor, HitIns), and the game never takes it
// back when it unloads that map: its own characters are never where no map is loaded. Another player's character is, and
// went on pointing at freed memory; about twenty places of the game read through that pointer without a check. Two of
// them are guarded (rules.cpp ground_guard, world.cpp param_row), each once it meets a destroyed floor: 29 times in 18 of
// 1096 test logs up to 3.8.0's test builds. Here the pointers go when the floors do, before any of the readers.

namespace coop::floors {

bool install();

}  // namespace coop::floors
