// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "freeplay.h"

#include "../../shared/vault.h"
#include "hook.h"
#include "log.h"

#include <windows.h>

#include <atomic>
#include <string>

namespace coop::freeplay {

namespace {

// Remastered's twin of src/coop/freeplay.cpp. The PTDE build swaps the game's import slots; here the system's own
// CreateFileW, MoveFileW and DeleteFileW are detoured (kernelbase.dll's, which kernel32.dll's of the same names jump
// to), as cutoff.cpp detours ws2_32.dll's lookups: the game's imports of them (callers 0x9A19C0, 0x9941A0, 0xD05090 and
// 0xD04560; 0xD05D90; 0x9930F0 and 0xD05AF0) are the only calls it has that write, rename or delete a file by a wide
// name (no MoveFileExW, CopyFileW or ReplaceFileW among its imports). The hooks see every such call in the process,
// and pass on at once whatever is not the save file (vault.h, is_save).

// The game's return to the title screen: [[kReturnStateVar]] = 2 (PTDE [[0x013784A4]]; its setter is 0x4F5800).
constexpr uintptr_t kReturnStateVar = 0x1C74DF8;

bool g_installed = false;
bool g_tried = false;

// A detour is live before its trampoline (the hook's way on to the system) has been stored: a call from another
// thread in that instant waits here for it.
std::atomic<bool> g_create_set{false}, g_move_set{false}, g_delete_set{false};

void wait_for(const std::atomic<bool>& set) {
    while (!set.load(std::memory_order_acquire)) SwitchToThread();
}

HANDLE WINAPI on_create(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
                        DWORD flags, HANDLE model) {
    wait_for(g_create_set);
    return vault::hk_create(name, access, share, security, disposition, flags, model);
}

BOOL WINAPI on_move(LPCWSTR from, LPCWSTR to) {
    wait_for(g_move_set);
    return vault::hk_move(from, to);
}

BOOL WINAPI on_delete(LPCWSTR name) {
    wait_for(g_delete_set);
    return vault::hk_delete(name);
}

void* system_function(const char* name) {
    void* at = nullptr;
    if (const HMODULE kbase = GetModuleHandleW(L"kernelbase.dll")) at = GetProcAddress(kbase, name);
    if (!at) {
        if (const HMODULE k32 = GetModuleHandleW(L"kernel32.dll")) at = GetProcAddress(k32, name);
    }
    return at;
}

void* hook_system(const char* name, void* hook) {
    void* at = system_function(name);
    if (!at) {
        LOG_ERROR("[coop] Free play: the system has no %s", name);
        return nullptr;
    }
    // System code: its bytes differ between Windows builds, so none are expected; SafetyHook decodes the
    // instructions it moves and refuses what it cannot move.
    void* trampoline = detour_abs(reinterpret_cast<uintptr_t>(at), nullptr, 0, hook);
    if (!trampoline) LOG_ERROR("[coop] Free play: the system's %s could not be hooked (%s)", name, last_error());
    return trampoline;
}

}  // namespace

bool install() {
    if (g_tried) return g_installed;
    g_tried = true;
    // Each hook passes straight through until the vault is armed, and arming needs all three (vault::ready, here
    // g_installed): one that went in while another failed changes nothing.
    vault::State& v = vault::state();
    bool ok = true;
    if (void* t = hook_system("CreateFileW", reinterpret_cast<void*>(&on_create))) {
        v.create = reinterpret_cast<vault::CreateFileFn>(t);
        g_create_set.store(true, std::memory_order_release);
    } else {
        ok = false;
    }
    if (void* t = ok ? hook_system("MoveFileW", reinterpret_cast<void*>(&on_move)) : nullptr) {
        v.move = reinterpret_cast<vault::MoveFileFn>(t);
        g_move_set.store(true, std::memory_order_release);
    } else {
        ok = false;
    }
    if (void* t = ok ? hook_system("DeleteFileW", reinterpret_cast<void*>(&on_delete)) : nullptr) {
        v.del = reinterpret_cast<vault::DeleteFileFn>(t);
        g_delete_set.store(true, std::memory_order_release);
    } else {
        ok = false;
    }
    if (!ok) {
        LOG_ERROR("[coop] Free play is not available: the save file cannot be kept out of the game's reach here");
        return false;
    }
    g_installed = true;
    LOG_INFO("[coop] Free play: the save vault is ready (the system's CreateFileW, MoveFileW and DeleteFileW)");
    return true;
}

bool available() { return g_installed && vault::ready(); }

bool arm(const char* why) {
    if (!available()) return false;
    if (vault::armed()) return true;
    vault::arm();
    LOG_INFO("[coop] Free play: the vault is armed (%s): nothing reaches the save file until the title screen", why);
    return true;
}

bool armed() { return vault::armed(); }

void tick() {
    for (const std::string& line : vault::notes()) LOG_INFO("[coop] Free play vault: %s", line.c_str());
}

void disarm(const char* why) {
    if (!vault::armed()) return;
    const vault::Report r = vault::disarm();
    tick();
    LOG_INFO("[coop] Free play: the vault is put away (%s): %u writing call(s) of the game went to the scratch file%s, "
             "%d save file(s) checked, %d changed, %d not readable for the check", why, r.redirected,
             r.refused ? (", " + std::to_string(r.refused) + " refused").c_str() : "", r.files, r.changed, r.unread);
    if (r.changed) {
        LOG_ERROR("[coop] Free play: %d save file(s) changed while the vault was armed; %d put back from the copy "
                  "kept when free play began (the changed file is beside it, .freeplay-changed)", r.changed,
                  r.restored);
    }
}

bool request_title() {
    uintptr_t p = 0;
    if (!read_ptr(va(kReturnStateVar), &p) || !p) return false;
    const uint32_t two = 2;
    return write(p, &two, sizeof(two));
}

bool title_asked() {
    uintptr_t p = 0;
    uint32_t v = 0;
    return read_ptr(va(kReturnStateVar), &p) && p && read32(p, &v) && v != 0;
}

}  // namespace coop::freeplay
