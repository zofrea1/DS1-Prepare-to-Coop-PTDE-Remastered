// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// Offline test of the free play vault (src/shared/vault.h): the hooks are called as the game would call the system,
// on a folder of this test's own, and the "real" save must come through every armed stretch unchanged.
// tests\build_vault_test.bat builds and runs it; exit code 0 when all pass.

#include "../src/shared/vault.h"

#include <cstdio>
#include <string>

namespace {

using namespace coop;

int g_failed = 0, g_checks = 0;

#define CHECK(cond)                                                    \
    do {                                                               \
        ++g_checks;                                                    \
        if (!(cond)) {                                                 \
            ++g_failed;                                                \
            std::printf("FAILED line %d: %s\n", __LINE__, #cond);      \
        }                                                              \
    } while (0)

std::wstring g_dir;

std::wstring in_dir(const wchar_t* name) { return g_dir + L"\\" + name; }

// Straight to the system: the test's own look at the files.
bool put(const std::wstring& path, const std::string& text) {
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &n, nullptr) && n == text.size();
    CloseHandle(h);
    return ok;
}

std::string get(const std::wstring& path) {
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "<none>";
    char b[256];
    DWORD n = 0;
    ReadFile(h, b, sizeof(b), &n, nullptr);
    CloseHandle(h);
    return std::string(b, n);
}

bool there(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// As the game: through the hooks.
bool game_write(const std::wstring& path, const std::string& text, DWORD disposition = CREATE_ALWAYS) {
    const HANDLE h = vault::hk_create(path.c_str(), GENERIC_WRITE, 0, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &n, nullptr) && n == text.size();
    CloseHandle(h);
    return ok;
}

std::string game_read(const std::wstring& path) {
    const HANDLE h =
        vault::hk_create(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "<none>";
    char b[256];
    DWORD n = 0;
    ReadFile(h, b, sizeof(b), &n, nullptr);
    CloseHandle(h);
    return std::string(b, n);
}

void clean() {
    for (const wchar_t* n : {L"DRAKS0005.co2", L"DRAKS0005.co2.freeplay", L"DRAKS0005.co2.before-freeplay",
                             L"DRAKS0005.co2.freeplay-changed", L"DRAKS0005.co2.bak", L"DRAKS0005.co2.bak.freeplay",
                             L"DRAKS0005.co2.bak.before-freeplay", L"other.txt", L"temp.bin"}) {
        DeleteFileW(in_dir(n).c_str());
    }
}

void test_names() {
    CHECK(vault::is_save(L"C:\\Users\\x\\Documents\\NBGI\\DarkSouls\\DRAKS0005.co2"));
    CHECK(vault::is_save(L"draks0005.sl2"));
    CHECK(vault::is_save(L"C:/a/b/DRAKS0005.ptc"));
    CHECK(vault::is_save(L"D:DRAKS0005.sl2.bak"));
    CHECK(!vault::is_save(L"C:\\a\\DRAKS0005.co2.freeplay"));
    CHECK(!vault::is_save(L"C:\\a\\DRAKS0005.co2.before-freeplay"));
    CHECK(!vault::is_save(L"C:\\a\\DRAKS0005.co2.FREEPLAY-CHANGED"));
    CHECK(!vault::is_save(L"C:\\DRAKS0005\\other.txt"));
    CHECK(!vault::is_save(L"C:\\a\\XDRAKS0005.co2"));
    CHECK(!vault::is_save(L""));
    CHECK(!vault::is_save(nullptr));
    CHECK(vault::writes(GENERIC_WRITE, OPEN_EXISTING, 0));
    CHECK(vault::writes(GENERIC_READ, CREATE_ALWAYS, 0));
    CHECK(vault::writes(GENERIC_READ, OPEN_ALWAYS, 0));
    CHECK(vault::writes(GENERIC_READ, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE));
    CHECK(vault::writes(DELETE, OPEN_EXISTING, 0));
    CHECK(!vault::writes(GENERIC_READ, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN));
    CHECK(!vault::writes(FILE_READ_ATTRIBUTES | SYNCHRONIZE, OPEN_EXISTING, 0));
}

void test_not_armed() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(!vault::armed());
    CHECK(game_write(save, "home-1"));
    CHECK(get(save) == "home-1");
    CHECK(!there(save + L".freeplay"));
    // A scratch file left by a run that ended in free play goes the first time the game opens this save.
    CHECK(put(save + L".freeplay", "stale"));
    CHECK(game_read(save) == "home-1");
    // (swept once a run for each save: this save was opened above already, so the sweep has run; a new one is)
    const std::wstring other = in_dir(L"DRAKS0005.co2.bak");
    CHECK(put(other, "bak"));
    CHECK(put(other + L".freeplay", "stale"));
    CHECK(game_read(other) == "bak");
    CHECK(!there(other + L".freeplay"));
    DeleteFileW((save + L".freeplay").c_str());
}

void test_armed_writes() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    CHECK(put(save + L".freeplay", "stale from another run"));
    CHECK(vault::arm());
    CHECK(vault::armed());
    // Another file is none of the vault's.
    CHECK(game_write(in_dir(L"other.txt"), "x"));
    CHECK(get(in_dir(L"other.txt")) == "x");
    // The save, written whole.
    CHECK(game_write(save, "free-1"));
    CHECK(get(save) == "home");
    CHECK(get(save + L".freeplay") == "free-1");
    CHECK(get(save + L".before-freeplay") == "home");
    // Read back: the real one.
    CHECK(game_read(save) == "home");
    // Opened for update in place: the scratch file, which holds what the game last wrote.
    {
        const HANDLE h = vault::hk_create(save.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0,
                                          nullptr);
        CHECK(h != INVALID_HANDLE_VALUE);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD n = 0;
            CHECK(WriteFile(h, "FREE", 4, &n, nullptr));
            CloseHandle(h);
        }
    }
    CHECK(get(save) == "home");
    CHECK(get(save + L".freeplay") == "FREE-1");
    // A rename to a backup and a new save, and the backup's delete.
    const std::wstring bak = in_dir(L"DRAKS0005.co2.bak");
    CHECK(vault::hk_move(save.c_str(), bak.c_str()));
    CHECK(get(save) == "home");
    CHECK(!there(bak));
    CHECK(get(bak + L".freeplay") == "FREE-1");
    CHECK(game_write(save, "free-2"));
    CHECK(vault::hk_delete(bak.c_str()));
    CHECK(!there(bak + L".freeplay"));
    CHECK(get(save) == "home");
    // A temporary file renamed onto the save.
    CHECK(put(in_dir(L"temp.bin"), "free-3"));
    CHECK(vault::hk_delete(save.c_str()));
    CHECK(get(save) == "home");
    CHECK(vault::hk_move(in_dir(L"temp.bin").c_str(), save.c_str()));
    CHECK(get(save) == "home");
    CHECK(get(save + L".freeplay") == "free-3");
    const vault::Report r = vault::disarm();
    CHECK(!vault::armed());
    CHECK(r.changed == 0 && r.restored == 0);
    CHECK(r.files == 2);
    CHECK(r.redirected >= 6 && r.refused == 0);
    CHECK(get(save) == "home");
    CHECK(!there(save + L".freeplay"));
    CHECK(!there(bak));
    CHECK(!there(save + L".freeplay-changed"));
    // Disarmed: the game's writes are its own again.
    CHECK(game_write(save, "home-2"));
    CHECK(get(save) == "home-2");
}

void test_leak_is_undone() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    CHECK(vault::arm());
    CHECK(game_write(save, "free"));
    CHECK(put(save, "leaked past the hooks"));  // what the vault exists to prevent
    const vault::Report r = vault::disarm();
    CHECK(r.changed == 1 && r.restored == 1);
    CHECK(get(save) == "home");
    CHECK(get(save + L".freeplay-changed") == "leaked past the hooks");
}

void test_no_save_yet() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(vault::arm());
    CHECK(game_write(save, "free"));
    CHECK(!there(save));
    CHECK(get(save + L".freeplay") == "free");
    vault::Report r = vault::disarm();
    CHECK(r.changed == 0);
    CHECK(!there(save) && !there(save + L".freeplay"));
    // And one that appeared during free play is set aside.
    CHECK(vault::arm());
    CHECK(game_write(save, "free"));
    CHECK(put(save, "leaked"));
    r = vault::disarm();
    CHECK(r.changed == 1 && r.restored == 0);
    CHECK(!there(save));
    CHECK(get(save + L".freeplay-changed") == "leaked");
}

void test_nothing_written() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    CHECK(vault::arm());
    CHECK(vault::arm());  // again: still armed, nothing forgotten
    CHECK(game_read(save) == "home");
    const vault::Report r = vault::disarm();
    CHECK(r.files == 0 && r.changed == 0 && r.redirected == 0);
    CHECK(get(save) == "home");
    CHECK(!there(save + L".before-freeplay"));
    const vault::Report again = vault::disarm();  // not armed: nothing
    CHECK(again.files == 0);
}

// Two spellings of the save (its whole path, and its name from its folder) are one file with one scratch file.
void test_spellings() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    wchar_t was[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, was);
    SetCurrentDirectoryW(g_dir.c_str());
    CHECK(vault::arm());
    CHECK(game_write(save, "free one"));
    CHECK(game_write(L"DRAKS0005.co2", "free two"));  // the same file: the scratch file is not made afresh
    CHECK(get(save + L".freeplay") == "free two");
    CHECK(game_write(L".\\DRAKS0005.co2", "free three", OPEN_EXISTING));
    CHECK(get(save + L".freeplay") == "free three");
    CHECK(get(save) == "home");
    const vault::Report r = vault::disarm();
    CHECK(r.files == 1 && r.changed == 0 && r.redirected == 3);
    CHECK(get(save) == "home");
    SetCurrentDirectoryW(was);
}

// A save another program holds open (unreadable) at the check is left alone: not moved, nothing put over it.
void test_unreadable_at_check() {
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    CHECK(vault::arm());
    CHECK(game_write(save, "free"));
    const HANDLE held = CreateFileW(save.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);  // no sharing
    CHECK(held != INVALID_HANDLE_VALUE);
    const vault::Report r = vault::disarm();
    CloseHandle(held);
    CHECK(r.files == 1 && r.changed == 0 && r.unread == 1 && r.restored == 0);
    CHECK(get(save) == "home");
    CHECK(!there(save + L".freeplay-changed"));
    CHECK(!there(save + L".freeplay"));
    CHECK(get(save + L".before-freeplay") == "home");
}

// The vault's own files are never taken for a save, whatever follows their suffix; and a call made from inside the
// vault (the lock's holder) goes straight through.
void test_own_files_and_calls() {
    CHECK(!vault::is_save(L"C:\\x\\DRAKS0005.sl2.before-freeplay.kept-1f"));
    CHECK(!vault::is_save(L"DRAKS0005.sl2.freeplay.tmp"));
    CHECK(vault::is_save(L"DRAKS0005.sl2.tmp"));
    clean();
    const std::wstring save = in_dir(L"DRAKS0005.co2");
    CHECK(put(save, "home"));
    CHECK(vault::arm());
    {
        vault::Hold hold(vault::state());
        // As the system calling back into a hook under the vault's lock: no second lock, no redirection.
        const HANDLE h = vault::hk_create(save.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                          OPEN_EXISTING, 0, nullptr);
        CHECK(h != INVALID_HANDLE_VALUE);
        CloseHandle(h);
    }
    const vault::Report r = vault::disarm();
    CHECK(r.files == 0 && r.redirected == 0);
    CHECK(get(save) == "home" && !there(save + L".freeplay"));
}

}  // namespace

int main() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_dir = std::wstring(temp) + L"ptc-vault-test-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_dir.c_str(), nullptr);
    vault::State& s = vault::state();
    CHECK(!vault::ready());
    CHECK(!vault::arm());  // no hooks, no vault
    s.create = &CreateFileW;
    s.move = &MoveFileW;
    s.del = &DeleteFileW;
    CHECK(vault::ready());
    test_names();
    test_not_armed();
    test_armed_writes();
    test_leak_is_undone();
    test_no_save_yet();
    test_nothing_written();
    test_spellings();
    test_unreadable_at_check();
    test_own_files_and_calls();
    clean();
    RemoveDirectoryW(g_dir.c_str());
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
