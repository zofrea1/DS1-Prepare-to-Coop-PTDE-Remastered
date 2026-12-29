// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "npcfight.h"

#include "fpsu_buildcfg.h"
#include "game.h"
#include "hook.h"
#include "items.h"
#include "knell.h"
#include "log.h"
#include "motion.h"
#include "rules.h"
#include "spectate.h"
#include "world.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

// Remastered's twin of PTDE's src/coop/npcfight.cpp: the code of it is src/shared/npcfight_play.inc, the same in both
// editions. Here is what differs.

namespace coop::npcfight {

namespace {

using Chr = uintptr_t;
constexpr uintptr_t kHealth = 0x3E8, kMostHealth = 0x3EC;  // PTDE +0x2D4, +0x2D8
// A character put at a place, as the maps' scripts do it (0x480080; PTDE 0xD71A90): ChrIns vt+0x628(character,
// position, rotation in radians, 1), then the bit 2 of +0x2A5.
constexpr uintptr_t kPutAt = 0x628, kPutFlags = 0x2A5;

bool read_health(Chr chr, int* health, int* most) {
    uint32_t a = 0, b = 0;
    if (!read32(chr + kHealth, &a) || !read32(chr + kMostHealth, &b)) return false;
    *health = static_cast<int>(a);
    *most = static_cast<int>(b);
    return true;
}

#if FPSU_DIAGNOSTICS
void set_health(Chr chr, int health) {
    __try {
        *ptr<int>(chr + kHealth) = health;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
#endif

bool move_player(const game::Vec3& to, float angle) {
    using PutFn = void (*)(uintptr_t, const float*, const float*, uint8_t);
    const Chr me = game::player();
    uintptr_t vt = 0, fn = 0;
    if (!me || !read_ptr(me, &vt) || !read_ptr(vt + kPutAt, &fn) || !fn) return false;
    alignas(16) const float at[4] = {to.x, to.y, to.z, 1.0f};
    alignas(16) const float turn[4] = {0.0f, angle, 0.0f, 0.0f};
    __try {
        reinterpret_cast<PutFn>(fn)(me, at, turn, 1);
        *ptr<uint8_t>(me + kPutFlags) |= 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

}  // namespace

}  // namespace coop::npcfight

#include "../../shared/npcfight_play.inc"
