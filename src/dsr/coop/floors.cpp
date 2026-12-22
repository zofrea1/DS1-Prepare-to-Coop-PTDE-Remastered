// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "floors.h"

#include "game.h"
#include "hook.h"
#include "log.h"
#include "players.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>

namespace coop::floors {

namespace {

// A block's collisions destroyed and freed: 0x3E93C0 (PTDE 0xDD2670), rcx = the collision manager's entry of the block
// (+0x48 the count, +0x50 the collisions, 0xC8 bytes each, their block at +0x1B). The block's unload, the making of new
// ones and the entry's destructor all come here.
constexpr uintptr_t kFreeFloors = 0x3E93C0;
// mov [rsp+20h],rbx ; push r14 ; sub rsp,20h ; mov [rsp+30h],rbp
const uint8_t kFreeFloorsCode[16] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x41, 0x56, 0x48,
                                     0x83, 0xEC, 0x20, 0x48, 0x89, 0x6C, 0x24, 0x30};
constexpr uintptr_t kEntryCount = 0x48, kEntryFloors = 0x50, kFloorSize = 0xC8, kFloorBlock = 0x1B;

// The character's floor (PTDE +0x29C), and the ground its physics last found ([[chr+0x68]+0x28]+0x1E8, its kind at
// +0x1D8: -1 none), which is the same collision.
constexpr uintptr_t kChrFloor = 0x370;
constexpr uintptr_t kChrMods = 0x68, kModsCtrl = 0x28, kCtrlGround = 0x1E8, kCtrlGroundKind = 0x1D8;

// WorldChrMan: the players (records of 0x38, the character first), and the characters of each block ({set, block,
// WorldBlockChr} of 0x18; a set {count, +8 its records of 0x38, the character first}).
constexpr uintptr_t kPlayerCount = 0x38, kPlayers = 0x40, kSetCount = 0x180, kSets = 0x188, kSetSize = 0x18, kRecord = 0x38;

// FieldArea's places for a floor the views and the cutscenes put there (rules.cpp draw_from_loaded): the one drawn from
// for a frame, and eight more to stream around.
constexpr uintptr_t kFieldAreaVar = 0x1C7A058;
constexpr uintptr_t kFaFloorOnce = 0x70, kFaStreamExtra = 0x90;
constexpr int kFaStreamExtraSlots = 8;

using FreeFn = void (*)(uintptr_t entry);
FreeFn g_free = nullptr;

struct Range {
    uintptr_t from = 0, to = 0;
    bool has(uintptr_t p) const { return p >= from && p < to; }
};

const uintptr_t kNone = 0;

// The freed floors taken from the character. True when it had one.
bool take(uintptr_t chr, const Range& r) {
    uintptr_t floor = 0, mods = 0, ctrl = 0, ground = 0;
    bool had = false;
    if (read_ptr(chr + kChrFloor, &floor) && r.has(floor)) had = write(chr + kChrFloor, &kNone, sizeof(kNone));
    if (read_ptr(chr + kChrMods, &mods) && mods && read_ptr(mods + kModsCtrl, &ctrl) && ctrl &&
        read_ptr(ctrl + kCtrlGround, &ground) && r.has(ground)) {
        const int32_t no_kind = -1;
        had = write(ctrl + kCtrlGround, &kNone, sizeof(kNone)) || had;
        write(ctrl + kCtrlGroundKind, &no_kind, sizeof(no_kind));
    }
    return had;
}

void on_free(uintptr_t entry) {
    uintptr_t floors = 0, wcm = 0, arr = 0, field = 0;
    uint32_t count = 0, n = 0, sets = 0;
    if (!read_ptr(entry + kEntryFloors, &floors) || !floors || !read32(entry + kEntryCount, &count) || !count ||
        count > 100000) {
        return;
    }
    const Range r{floors, floors + count * kFloorSize};
    uint8_t block = 0xFF;
    read8(floors + kFloorBlock, &block);
    int players = 0, others = 0, slots = 0;
    // Our own character is the game's to move: its map goes only with a load.
    const uintptr_t own = game::player();
    if (read_ptr(va(game::kWorldChrManVar), &wcm) && wcm) {
        if (read32(wcm + kPlayerCount, &n) && read_ptr(wcm + kPlayers, &arr) && arr) {
            for (uint32_t i = 0; i < n && i < static_cast<uint32_t>(players::kMaxPlayers); ++i) {
                uintptr_t chr = 0;
                if (read_ptr(arr + i * kRecord, &chr) && chr && chr != own && take(chr, r)) ++players;
            }
        }
        if (!read32(wcm + kSetCount, &sets) || sets > 64) sets = 0;
        for (uint32_t s = 0; s < sets; ++s) {
            uintptr_t set = 0, list = 0;
            uint32_t size = 0;
            if (!read_ptr(wcm + kSets + s * kSetSize, &set) || !set || !read32(set, &size) || size > 4096 ||
                !read_ptr(set + 8, &list) || !list) {
                continue;
            }
            for (uint32_t i = 0; i < size; ++i) {
                uintptr_t chr = 0;
                if (read_ptr(list + i * kRecord, &chr) && chr && chr != own && take(chr, r)) ++others;
            }
        }
    }
    if (read_ptr(va(kFieldAreaVar), &field) && field) {
        uintptr_t hit = 0;
        if (read_ptr(field + kFaFloorOnce, &hit) && r.has(hit)) {
            slots += write(field + kFaFloorOnce, &kNone, sizeof(kNone));
        }
        for (int i = 0; i < kFaStreamExtraSlots; ++i) {
            const uintptr_t slot = field + kFaStreamExtra + static_cast<uintptr_t>(i) * 8;
            if (read_ptr(slot, &hit) && r.has(hit)) slots += write(slot, &kNone, sizeof(kNone));
        }
    }
    static int lines = 0;
    if ((players || others || slots) && ++lines <= 60) {
        LOG_INFO("[coop] Floors: block %d is let go: its floors are taken from the characters that had one (%d "
                 "player(s), %d other(s), %d in the view)", static_cast<int>(static_cast<int8_t>(block)), players, others,
                 slots);
    }
}

void hk_free(uintptr_t entry) {
    on_free(entry);
    g_free(entry);
}

}  // namespace

bool install() {
    g_free = reinterpret_cast<FreeFn>(
        detour(kFreeFloors, kFreeFloorsCode, sizeof(kFreeFloorsCode), reinterpret_cast<void*>(&hk_free)));
    if (g_free) return true;
    LOG_ERROR("[coop] Floors: the unload of a map did not match this build (%s): another player's character keeps its "
              "floor there until its own update meets it", last_error());
    return false;
}

}  // namespace coop::floors
