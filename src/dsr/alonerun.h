// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

#include "extension.h"

// Remastered started without the co-op (PrepareToCoop = launcher, and no launcher; or PrepareToCoop = false): the FPS Unlock
// alone, as its own download has it, its online guard included, with the settings of DSR-Coop-FPS-Unlock.ini. The game uses its
// own save file; no guard, hook or thread of the co-op is in it. The one thing added is a line on the title screen that says how
// the co-op is started, drawn only where the FPS Unlock draws its settings page.
const DsrExtension* alone_run();
