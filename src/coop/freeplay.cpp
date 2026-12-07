// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "freeplay.h"

#include "../shared/vault.h"
#include "hook.h"
#include "log.h"

#include <windows.h>

#include <string>

namespace coop::freeplay {

namespace {

// The game's import slots for the three file calls its save goes through (DARKSOULS.exe's import address table).
// CreateFileW's callers are the file device's open functions (0x6B7000 .. 0x6B7FC0) and the C runtime's; MoveFileW's
// is 0x6B84F0 and DeleteFileW's 0x6B81D0 and 0x6B7F50, the file device's rename and remove. The game imports no other
// call that writes, renames or replaces a file by a wide name (no MoveFileExW, CopyFileW or ReplaceFileW).
constexpr uint32_t kImportCreateFileW = 0x010CC180;
constexpr uint32_t kImportMoveFileW = 0x010CC170;
constexpr uint32_t kImportDeleteFileW = 0x010CC178;

// The game's return to the title screen: [[kReturnStateVar]] = 2, as its own ReturnMapSelect (0xD5E1C0) writes it.
constexpr uint32_t kReturnStateVar = 0x013784A4;

bool g_installed = false;
bool g_tried = false;

// The slot holds the system's function (kernel32's export, or what it forwards to), or at least code: another tool's
// hook on the same import is called through, as ours would be by it.
bool is_code(uint32_t addr) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<void*>(static_cast<uintptr_t>(addr)), &mbi, sizeof(mbi))) return false;
    constexpr DWORD kExec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return mbi.State == MEM_COMMIT && (mbi.Protect & kExec) != 0;
}

bool slot_ok(uint32_t slot, const char* name, uint32_t* value) {
    if (!read32(slot, value) || !*value) {
        LOG_ERROR("[coop] Free play: the game's import of %s is not at %08X", name, slot);
        return false;
    }
    const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    const HMODULE kbase = GetModuleHandleW(L"kernelbase.dll");
    const auto in_k32 = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(k32 ? GetProcAddress(k32, name) : nullptr));
    const auto in_kbase =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kbase ? GetProcAddress(kbase, name) : nullptr));
    if (*value == in_k32 || *value == in_kbase) return true;
    if (!is_code(*value)) {
        LOG_ERROR("[coop] Free play: the game's import slot %08X does not hold %s (%08X)", slot, name, *value);
        return false;
    }
    LOG_INFO("[coop] Free play: the game's import of %s is already hooked by another tool (%08X); ours goes in front "
             "of it", name, *value);
    return true;
}

}  // namespace

bool install() {
    if (g_tried) return g_installed;
    g_tried = true;
    uint32_t create = 0, move = 0, del = 0;
    if (!slot_ok(kImportCreateFileW, "CreateFileW", &create) || !slot_ok(kImportMoveFileW, "MoveFileW", &move) ||
        !slot_ok(kImportDeleteFileW, "DeleteFileW", &del)) {
        LOG_ERROR("[coop] Free play is not available: the save file cannot be kept out of the game's reach here");
        return false;
    }
    // The system's functions first: a hook is live the moment its slot is swapped.
    vault::State& v = vault::state();
    v.create = reinterpret_cast<vault::CreateFileFn>(static_cast<uintptr_t>(create));
    v.move = reinterpret_cast<vault::MoveFileFn>(static_cast<uintptr_t>(move));
    v.del = reinterpret_cast<vault::DeleteFileFn>(static_cast<uintptr_t>(del));
    const bool a = swap_pointer(kImportCreateFileW, create, reinterpret_cast<const void*>(&vault::hk_create));
    const bool b = a && swap_pointer(kImportMoveFileW, move, reinterpret_cast<const void*>(&vault::hk_move));
    const bool c = b && swap_pointer(kImportDeleteFileW, del, reinterpret_cast<const void*>(&vault::hk_delete));
    if (!c) {
        // Whatever went in comes out again: a vault with a hole is no vault.
        if (b) swap_pointer(kImportMoveFileW, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&vault::hk_move)),
                            reinterpret_cast<const void*>(static_cast<uintptr_t>(move)));
        if (a) swap_pointer(kImportCreateFileW, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&vault::hk_create)),
                            reinterpret_cast<const void*>(static_cast<uintptr_t>(create)));
        // (The system's functions stay named: a thread already inside a hook still needs its way out. Free play is
        // off all the same, g_installed.)
        LOG_ERROR("[coop] Free play is not available: the game's file calls could not be hooked");
        return false;
    }
    g_installed = true;
    LOG_INFO("[coop] Free play: the save vault is ready (the game's CreateFileW, MoveFileW and DeleteFileW imports)");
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
    uint32_t p = 0;
    if (!read32(kReturnStateVar, &p) || !p) return false;
    *ptr<uint32_t>(p) = 2;
    return true;
}

bool title_asked() {
    uint32_t p = 0, v = 0;
    return read32(kReturnStateVar, &p) && p && read32(p, &v) && v != 0;
}

}  // namespace coop::freeplay
