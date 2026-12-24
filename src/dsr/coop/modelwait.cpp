// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "modelwait.h"

#include "game.h"
#include "hook.h"
#include "log.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace coop::modelwait {

namespace {

// A character's map entity ([chr+0x18]) goes from 0 (away) to 1 (its files are asked for) to 2 (made). In state 1 the
// update (0x31FAB0) asks the character whether its files are here (vtable +0x50, 0x31F170: the holder at chr+0x30 is in
// state 6) and then makes it (vtable +0x40, an enemy's 0x349FD0). The holder gets to 6 when its resource ([holder+0x28])
// has +0xD6 set, "all files here" (0x347780), which is worked out once and kept. The making takes the model through
// 0x347AE0 (the model file [res+0x30], or [res+0x40] without one; loaded when its byte +0x38 is 4; the model at +0x58)
// and reads from it without a look: 0x34A16C, an access violation at address 0x28 when there is none. Seen once in some
// 60 loads: a guest came into Darkroot Garden and the game ended while it made c2380_0002; why that file was not there
// is not known (the dump holds none of it).
//
// So the enemies' answer also needs the model itself. Without it the game goes on waiting as it does for any file
// (vtable +0x90), and after kRetryMs the holder is sent to state 7: the game's own way to let a resource go (7, 4, 0)
// and, the enemy still being wanted, to ask for it anew (1, 2, 3, 5, 6).
constexpr uintptr_t kReadySlot = 0x1322EB8;  // the enemies' vtable 0x1322E68 + 0x50
constexpr uintptr_t kReady = 0x31F170;
constexpr uintptr_t kChrEntity = 0x18;
constexpr uintptr_t kEntState = 0x10;
constexpr uintptr_t kChrHolder = 0x30;
constexpr uintptr_t kChrEntityId = 0x2B0;
constexpr uintptr_t kHolderNext = 0x1C;
constexpr uintptr_t kHolderRes = 0x28;
constexpr uintptr_t kResModelFile = 0x30;
constexpr uintptr_t kResOtherFile = 0x40;
constexpr uintptr_t kFileState = 0x38;
constexpr uintptr_t kFileModel = 0x58;
constexpr ULONGLONG kRetryMs = 2000;
constexpr ULONGLONG kStaleMs = 60000;

using ReadyFn = bool(__fastcall*)(uintptr_t chr);
ReadyFn g_ready = nullptr;

struct Wait {
    ULONGLONG since = 0, retried = 0;
};
std::mutex g_mutex;
std::unordered_map<uintptr_t, Wait> g_waits;
std::atomic<ULONGLONG> g_gap_until{0};
std::atomic<bool> g_any{false};
int g_lines = 0;

bool __fastcall hk_ready(uintptr_t chr) {
    if (!g_ready(chr)) return false;
    uintptr_t ent = 0, holder = 0, res = 0, file = 0, model = 0;
    uint32_t state = 0;
    if (!read_ptr(chr + kChrEntity, &ent) || !ent || !read32(ent + kEntState, &state) || state != 1) return true;
    if (!read_ptr(chr + kChrHolder, &holder) || !holder) return true;
    uint8_t loaded = 0;
    if (read_ptr(holder + kHolderRes, &res) && res) {
        if (!read_ptr(res + kResModelFile, &file) || !file) read_ptr(res + kResOtherFile, &file);
        if (file && read(file + kFileState, &loaded, 1) && loaded == 4) read_ptr(file + kFileModel, &model);
    }
    const ULONGLONG now = GetTickCount64();
    const bool gap = now < g_gap_until;
    if (model && !gap && !g_any) return true;
    std::lock_guard<std::mutex> lock(g_mutex);
    uint32_t id = 0;
    read32(chr + kChrEntityId, &id);
    auto it = g_waits.find(chr);
    if (it != g_waits.end() && now - it->second.retried > kStaleMs) {  // another character's, long ago
        g_waits.erase(it);
        it = g_waits.end();
    }
    if (model && !gap) {
        if (it != g_waits.end()) {
            if (++g_lines <= 200) {
                LOG_INFO("[coop] Enemy %llX (entity %d): its model is here after %llu ms: made now",
                         static_cast<unsigned long long>(chr), static_cast<int>(id), now - it->second.since);
            }
            g_waits.erase(it);
        }
        g_any = !g_waits.empty();
        return true;
    }
    if (it == g_waits.end()) {
        if (g_waits.size() > 512) g_waits.clear();
        g_waits[chr] = {now, now};
        g_any = true;
        if (++g_lines <= 200) {
            LOG_INFO("[coop] Enemy %llX (entity %d) has no model although the game calls its files loaded (resource "
                     "%llX, file %llX, state %u%s): it waits (the game would have crashed)",
                     static_cast<unsigned long long>(chr), static_cast<int>(id), static_cast<unsigned long long>(res),
                     static_cast<unsigned long long>(file), loaded, gap ? "; a test" : "");
        }
        return false;
    }
    if (now - it->second.retried >= kRetryMs) {
        it->second.retried = now;
        const uint32_t let_go = 7;
        write(holder + kHolderNext, &let_go, sizeof(let_go));
        if (++g_lines <= 200) {
            LOG_INFO("[coop] Enemy %llX (entity %d): its files are let go and asked for again",
                     static_cast<unsigned long long>(chr), static_cast<int>(id));
        }
    }
    return false;
}

}  // namespace

bool install() {
    uintptr_t old = 0;
    g_ready = reinterpret_cast<ReadyFn>(va(kReady));
    if (!swap_pointer(kReadySlot, kReady, reinterpret_cast<const void*>(&hk_ready), &old)) {
        LOG_ERROR("[coop] The check for an enemy's model is not in: %s", last_error());
        return false;
    }
    LOG_INFO("[coop] An enemy is made only once its model is there (0x%llX)",
             static_cast<unsigned long long>(kReadySlot));
    return true;
}

void test_gap(int ms) { g_gap_until = GetTickCount64() + static_cast<ULONGLONG>(ms < 0 ? 0 : ms); }

}  // namespace coop::modelwait
