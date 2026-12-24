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

// The Remastered twin (src/dsr/coop/modelwait.cpp) tells the story: the game takes "all files here" for the model being
// there and reads from it without a look, which ended a Remastered guest's game on 2026-12-24. This game has the same
// code: the update 0xE6AC50 asks vtable +0x28 (0xE67E30: the holder chr+0x18 is in state 6), then makes the enemy
// (vtable +0x20, 0xE5AD70), whose 0xE5AEFD reads the model +0x18; the model file is [res+0x1C], or [res+0x24] without
// one, loaded when its byte +0x20 is 4, the model at +0x30.
//
// So the enemies' answer also needs the model itself. Without it the game goes on waiting as it does for any file, and
// after kRetryMs the holder is sent to state 7: the game's own way to let a resource go (7, 4, 0) and, the enemy still
// being wanted, to ask for it anew.
constexpr uint32_t kReadySlot = 0x11897C4;  // the enemies' vtable 0x118979C + 0x28
constexpr uint32_t kReady = 0xE67E30;
constexpr uint32_t kChrEntity = 0x0C;
constexpr uint32_t kEntState = 0x08;
constexpr uint32_t kChrHolder = 0x18;
constexpr uint32_t kChrEntityId = 0x208;
constexpr uint32_t kHolderNext = 0x14;
constexpr uint32_t kHolderRes = 0x20;
constexpr uint32_t kResModelFile = 0x1C;
constexpr uint32_t kResOtherFile = 0x24;
constexpr uint32_t kFileState = 0x20;
constexpr uint32_t kFileModel = 0x30;
constexpr ULONGLONG kRetryMs = 2000;
constexpr ULONGLONG kStaleMs = 60000;

using ReadyFn = bool(__fastcall*)(uint32_t chr, uint32_t edx);  // __thiscall
ReadyFn g_ready = nullptr;

struct Wait {
    ULONGLONG since = 0, retried = 0;
};
std::mutex g_mutex;
std::unordered_map<uint32_t, Wait> g_waits;
std::atomic<ULONGLONG> g_gap_until{0};
std::atomic<bool> g_any{false};
int g_lines = 0;

bool __fastcall hk_ready(uint32_t chr, uint32_t edx) {
    if (!g_ready(chr, edx)) return false;
    uint32_t ent = 0, holder = 0, res = 0, file = 0, model = 0;
    uint32_t state = 0;
    if (!read32(chr + kChrEntity, &ent) || !ent || !read32(ent + kEntState, &state) || state != 1) return true;
    if (!read32(chr + kChrHolder, &holder) || !holder) return true;
    uint8_t loaded = 0;
    if (read32(holder + kHolderRes, &res) && res) {
        if (!read32(res + kResModelFile, &file) || !file) read32(res + kResOtherFile, &file);
        if (file && read8(file + kFileState, &loaded) && loaded == 4) read32(file + kFileModel, &model);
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
                LOG_INFO("[coop] Enemy %X (entity %d): its model is here after %llu ms: made now",
                         chr, static_cast<int>(id), now - it->second.since);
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
            LOG_INFO("[coop] Enemy %X (entity %d) has no model although the game calls its files loaded (resource "
                     "%X, file %X, state %u%s): it waits (the game would have crashed)",
                     chr, static_cast<int>(id), res,
                     file, loaded, gap ? "; a test" : "");
        }
        return false;
    }
    if (now - it->second.retried >= kRetryMs) {
        it->second.retried = now;
        *ptr<uint32_t>(holder + kHolderNext) = 7;
        if (++g_lines <= 200) {
            LOG_INFO("[coop] Enemy %X (entity %d): its files are let go and asked for again",
                     chr, static_cast<int>(id));
        }
    }
    return false;
}

}  // namespace

bool install() {
    uint32_t old = 0;
    g_ready = reinterpret_cast<ReadyFn>(kReady);
    if (!swap_pointer(kReadySlot, kReady, reinterpret_cast<const void*>(&hk_ready), &old)) {
        LOG_ERROR("[coop] The check for an enemy's model is not in");
        return false;
    }
    LOG_INFO("[coop] An enemy is made only once its model is there (0x%X)",
             kReadySlot);
    return true;
}

void test_gap(int ms) { g_gap_until = GetTickCount64() + static_cast<ULONGLONG>(ms < 0 ? 0 : ms); }

}  // namespace coop::modelwait
