// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// An enemy is made only once its model is really there (a crash of the game's own, two-PC test of 2026-12-24).

namespace coop::modelwait {

bool install();
// RemoteControl `modelgap MS` (tests): for MS milliseconds every enemy about to be made counts as having no model.
void test_gap(int ms);

}  // namespace coop::modelwait
