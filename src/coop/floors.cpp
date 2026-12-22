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
#include <cstring>

namespace coop::floors {

namespace {

// A block's collisions destroyed and freed: 0xDD2670, edi = the collision manager's entry of the block (+0x3C the count,
// +0x40 the collisions, 0x84 bytes each, their block at +0xF). The block's unload (0xDDE740 -> 0xDD3F80), the making of
// new ones and the entry's destructor all come here.
constexpr uint32_t kFreeFloors = 0x00DD2670;
const uint8_t kFreeFloorsCode[5] = {0x51, 0x8B, 0x4F, 0x4C, 0x53};  // push ecx ; mov ecx,[edi+4Ch] ; push ebx
constexpr uint32_t kEntryCount = 0x3C, kEntryFloors = 0x40, kFloorSize = 0x84, kFloorBlock = 0xF;

// The character's floor, and the ground its physics last found ([[chr+0x28]+0x1C]+0x1C8, its kind at +0x1B8: -1 none),
// which is the same collision.
constexpr uint32_t kChrFloor = 0x29C;
constexpr uint32_t kChrMods = 0x28, kModsCtrl = 0x1C, kCtrlGround = 0x1C8, kCtrlGroundKind = 0x1B8;

// WorldChrMan: the players (records of 0x20, the character first), and the characters of each block ({set, block,
// WorldBlockChr}; a set {count, its records of 0x20, the character first}).
constexpr uint32_t kPlayerCount = 0x24, kPlayers = 0x28, kSetCount = 0xE0, kSets = 0xE4, kSetSize = 12, kRecord = 0x20;

// FieldArea's places for a floor the views and the cutscenes put there (rules.cpp draw_from_loaded): the one drawn from
// for a frame, and eight more to stream around.
constexpr uint32_t kFieldAreaVar = 0x01378520;
constexpr uint32_t kFaFloorOnce = 0x34, kFaStreamExtra = 0x44;
constexpr int kFaStreamExtraSlots = 8;

uint32_t g_back = kFreeFloors + sizeof(kFreeFloorsCode);

struct Range {
    uint32_t from = 0, to = 0;
    bool has(uint32_t p) const { return p >= from && p < to; }
};

// The freed floors taken from the character. True when it had one.
bool take(uint32_t chr, const Range& r) {
    uint32_t floor = 0, mods = 0, ctrl = 0, ground = 0;
    bool had = false;
    if (read32(chr + kChrFloor, &floor) && r.has(floor)) {
        *ptr<uint32_t>(chr + kChrFloor) = 0;
        had = true;
    }
    if (read32(chr + kChrMods, &mods) && mods && read32(mods + kModsCtrl, &ctrl) && ctrl &&
        read32(ctrl + kCtrlGround, &ground) && r.has(ground)) {
        *ptr<uint32_t>(ctrl + kCtrlGround) = 0;
        *ptr<int32_t>(ctrl + kCtrlGroundKind) = -1;
        had = true;
    }
    return had;
}

void __stdcall on_free(uint32_t entry) {
    uint32_t floors = 0, count = 0, wcm = 0, arr = 0, n = 0, sets = 0, field = 0;
    if (!read32(entry + kEntryFloors, &floors) || !floors || !read32(entry + kEntryCount, &count) || !count ||
        count > 100000) {
        return;
    }
    const Range r{floors, floors + count * kFloorSize};
    uint8_t block = 0xFF;
    read8(floors + kFloorBlock, &block);
    int players = 0, others = 0, slots = 0;
    __try {
        // Our own character is the game's to move: its map goes only with a load.
        const uint32_t own = game::player();
        if (read32(game::kWorldChrManVar, &wcm) && wcm) {
            if (read32(wcm + kPlayerCount, &n) && read32(wcm + kPlayers, &arr) && arr) {
                for (uint32_t i = 0; i < n && i < static_cast<uint32_t>(players::kMaxPlayers); ++i) {
                    uint32_t chr = 0;
                    if (read32(arr + i * kRecord, &chr) && chr && chr != own && take(chr, r)) ++players;
                }
            }
            if (!read32(wcm + kSetCount, &sets) || sets > 64) sets = 0;
            for (uint32_t s = 0; s < sets; ++s) {
                uint32_t set = 0, list = 0, size = 0;
                if (!read32(wcm + kSets + s * kSetSize, &set) || !set || !read32(set, &size) || size > 4096 ||
                    !read32(set + 4, &list) || !list) {
                    continue;
                }
                for (uint32_t i = 0; i < size; ++i) {
                    uint32_t chr = 0;
                    if (read32(list + i * kRecord, &chr) && chr && chr != own && take(chr, r)) ++others;
                }
            }
        }
        if (read32(kFieldAreaVar, &field) && field) {
            uint32_t hit = 0;
            if (read32(field + kFaFloorOnce, &hit) && r.has(hit)) {
                *ptr<uint32_t>(field + kFaFloorOnce) = 0;
                ++slots;
            }
            for (int i = 0; i < kFaStreamExtraSlots; ++i) {
                const uint32_t slot = field + kFaStreamExtra + static_cast<uint32_t>(i) * 4;
                if (read32(slot, &hit) && r.has(hit)) {
                    *ptr<uint32_t>(slot) = 0;
                    ++slots;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    static int lines = 0;
    if ((players || others || slots) && ++lines <= 60) {
        LOG_INFO("[coop] Floors: block %d is let go: its floors are taken from the characters that had one (%d "
                 "player(s), %d other(s), %d in the view)", static_cast<int>(static_cast<int8_t>(block)), players, others,
                 slots);
    }
}

__declspec(naked) void hk_free() {
    __asm {
        pushad
        push edi
        call on_free  // stdcall
        popad
        push ecx
        mov ecx, dword ptr [edi + 4Ch]
        push ebx
        jmp dword ptr [g_back]
    }
}

}  // namespace

bool install() {
    uint8_t jmp[5] = {0xE9};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&hk_free) - (kFreeFloors + 5));
    std::memcpy(jmp + 1, &rel, 4);
    if (patch(kFreeFloors, kFreeFloorsCode, jmp, sizeof(jmp))) return true;
    LOG_ERROR("[coop] Floors: the unload of a map did not match this build: another player's character keeps its floor "
              "there until its own update meets it");
    return false;
}

}  // namespace coop::floors
