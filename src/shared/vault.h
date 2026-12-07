// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The free play vault (3.1.0, docs/FREE-PLAY.md): while it is armed, nothing the game does reaches its save file.
//
// The game's save logic is left alone. Its file calls are hooked instead (each edition's freeplay.cpp puts hk_create,
// hk_move and hk_delete in place of the game's CreateFileW, MoveFileW and DeleteFileW), and while the vault is armed:
//   - an open of the save file that could write it (write access, or a disposition that creates or truncates), and a
//     rename or delete of it, goes to a scratch file beside it, "<save>.freeplay", made as a copy of the save at the
//     first such call;
//   - a read-only open goes to the real file, as always.
// So the real file is never opened for writing while free play is on: a crash, a power cut or a closed window leaves
// it as it was, with nothing to undo. The game's memory still holds the free play character and world, which is why
// free play ends only at the title screen (session.cpp): there the vault is disarmed, and the save the game loads next
// is the real one.
//
// A second line of defence, for a write that got past the hooks: at the first redirected call the real file's size
// and hash are noted and a copy is kept ("<save>.before-freeplay"); disarm() checks the real file against them, and
// one that changed is set aside ("<save>.freeplay-changed") and the copy put back.
//
// "The save file" is any file whose name starts with DRAKS0005 (the game's save in every edition and with every
// SaveExtension, and a backup beside it should the game ever make one), in whatever folder the game keeps it.
//
// Header-only and free of the game: both editions use it, and tests/vault_test.cpp runs it on a folder of its own.
// The hooks run on whatever thread the game saves from, so nothing here logs: notes() hands the lines to the game
// thread.

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <mutex>
#include <string>
#include <vector>

namespace coop::vault {

using CreateFileFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using MoveFileFn = BOOL(WINAPI*)(LPCWSTR, LPCWSTR);
using DeleteFileFn = BOOL(WINAPI*)(LPCWSTR);

constexpr wchar_t kSaveStem[] = L"DRAKS0005";
constexpr wchar_t kScratchSuffix[] = L".freeplay";
constexpr wchar_t kCopySuffix[] = L".before-freeplay";
constexpr wchar_t kChangedSuffix[] = L".freeplay-changed";

// One save-named file the armed vault has seen a writing call for.
struct Entry {
    std::wstring path;     // as the game named it
    bool existed = false;  // the real file was there at the first redirected call
    uint64_t size = 0;     // and its size and hash then
    uint64_t hash = 0;
    bool copy = false;     // "<path>.before-freeplay" was made
};

struct State {
    // The system's functions (the hooks' way past themselves). Set once, before the hooks go in.
    CreateFileFn create = nullptr;
    MoveFileFn move = nullptr;
    DeleteFileFn del = nullptr;
    std::atomic<bool> armed{false};
    std::atomic<unsigned> redirected{0};  // writing calls sent to the scratch file since the vault was armed
    std::atomic<unsigned> refused{0};     // writing calls refused (the scratch copy could not be made)
    std::mutex lock;                      // the rest
    std::vector<Entry> entries;
    std::vector<std::wstring> swept;  // saves whose stale scratch file was looked for (once a run)
    std::vector<std::string> notes;
};

inline State& state() {
    static State s;
    return s;
}

// What disarm() found.
struct Report {
    int files = 0;     // save-named files the vault redirected
    int changed = 0;   // real files that changed while armed (set aside, the copy put back)
    int restored = 0;  // of those, copies put back
    unsigned redirected = 0;
    unsigned refused = 0;
};

inline const wchar_t* file_name(const wchar_t* path) {
    const wchar_t* name = path;
    for (const wchar_t* p = path; *p; ++p) {
        if (*p == L'\\' || *p == L'/' || *p == L':') name = p + 1;
    }
    return name;
}

inline bool ends_with(const wchar_t* s, const wchar_t* suffix) {
    const size_t n = std::wcslen(s), m = std::wcslen(suffix);
    return n >= m && _wcsicmp(s + n - m, suffix) == 0;
}

// The game's save file (or a file it keeps beside it under the same name), and none of the vault's own.
inline bool is_save(const wchar_t* path) {
    if (!path || !*path) return false;
    const wchar_t* name = file_name(path);
    if (_wcsnicmp(name, kSaveStem, _countof(kSaveStem) - 1) != 0) return false;
    return !ends_with(name, kScratchSuffix) && !ends_with(name, kCopySuffix) && !ends_with(name, kChangedSuffix);
}

// An open that could change the file.
inline bool writes(DWORD access, DWORD disposition, DWORD flags) {
    constexpr DWORD kWrite = GENERIC_WRITE | GENERIC_ALL | MAXIMUM_ALLOWED | FILE_WRITE_DATA | FILE_APPEND_DATA |
                             FILE_WRITE_ATTRIBUTES | FILE_WRITE_EA | DELETE | WRITE_DAC | WRITE_OWNER;
    return (access & kWrite) != 0 || disposition != OPEN_EXISTING || (flags & FILE_FLAG_DELETE_ON_CLOSE) != 0;
}

inline std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

// (the lock held)
inline void note_locked(State& s, const std::string& line) {
    if (s.notes.size() < 64) s.notes.push_back(line);
}

// The lines the hooks left for the log, for the game thread.
inline std::vector<std::string> notes() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.lock);
    std::vector<std::string> out;
    out.swap(s.notes);
    return out;
}

// A file's size and FNV-1a hash, read through the system's own open. False when it is not there or cannot be read.
inline bool fingerprint(const std::wstring& path, uint64_t* size, uint64_t* hash) {
    State& s = state();
    if (!s.create) return false;
    const HANDLE h = s.create(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    uint64_t n = 0, v = 1469598103934665603ULL;
    std::vector<unsigned char> buf(1 << 16);
    bool ok = true;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr)) {
            ok = false;
            break;
        }
        if (got == 0) break;
        for (DWORD i = 0; i < got; ++i) {
            v ^= buf[i];
            v *= 1099511628211ULL;
        }
        n += got;
    }
    CloseHandle(h);
    *size = n;
    *hash = v;
    return ok;
}

inline bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// The scratch file of a save-named path, ready for a writing call: at the first one of this arming the real file is
// noted, copied aside and copied to the scratch file (`want_copy`: a call that needs the save's bytes there, which
// every one does but the target of a rename). False when that could not be done: the call is refused then, and the
// real file stays out of reach either way.
inline bool scratch_for(const wchar_t* path, bool want_copy, std::wstring* scratch) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.lock);
    *scratch = std::wstring(path) + kScratchSuffix;
    for (const Entry& e : s.entries) {
        if (_wcsicmp(e.path.c_str(), path) == 0) return true;
    }
    Entry e;
    e.path = path;
    e.existed = exists(e.path);
    if (s.del) s.del(scratch->c_str());  // a scratch file left from another run is not this one's
    if (e.existed) {
        if (!fingerprint(e.path, &e.size, &e.hash)) {
            note_locked(s, "the save file " + narrow(e.path) + " could not be read (error " +
                               std::to_string(GetLastError()) + "): the game's write is refused");
            return false;
        }
        const std::wstring copy = e.path + kCopySuffix;
        e.copy = CopyFileW(e.path.c_str(), copy.c_str(), FALSE) != 0;
        if (!e.copy) {
            note_locked(s, "no copy of the save file could be kept beside it (error " +
                               std::to_string(GetLastError()) + "): the game's write is refused");
            return false;
        }
        if (want_copy && !CopyFileW(e.path.c_str(), scratch->c_str(), FALSE)) {
            note_locked(s, "the scratch copy of the save file could not be made (error " +
                               std::to_string(GetLastError()) + "): the game's write is refused");
            return false;
        }
    }
    char b[160];
    std::snprintf(b, sizeof(b), " (%llu bytes, hash %016llx)", static_cast<unsigned long long>(e.size),
                  static_cast<unsigned long long>(e.hash));
    note_locked(s, "the game's writes of " + narrow(e.path) + " go to its scratch file from here on" +
                       (e.existed ? std::string(b) : std::string(" (no such file yet)")));
    s.entries.push_back(e);
    return true;
}

// Not armed: a scratch file left beside this save by a run that ended in free play (a crash, a closed window) is
// deleted, once a run for each save the game opens.
inline void sweep(const wchar_t* path) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.lock);
    for (const std::wstring& p : s.swept) {
        if (_wcsicmp(p.c_str(), path) == 0) return;
    }
    if (s.swept.size() < 16) s.swept.push_back(path);
    const std::wstring scratch = std::wstring(path) + kScratchSuffix;
    if (exists(scratch) && s.del && s.del(scratch.c_str())) {
        note_locked(s, "a scratch file left from an earlier free play was deleted (" + narrow(scratch) + ")");
    }
}

// ---------------------------------------------------------------- the hooks
inline HANDLE WINAPI hk_create(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                               DWORD disposition, DWORD flags, HANDLE model) {
    State& s = state();
    if (is_save(name)) {
        if (!s.armed.load(std::memory_order_acquire)) {
            sweep(name);
        } else if (writes(access, disposition, flags)) {
            std::wstring scratch;
            if (!scratch_for(name, true, &scratch)) {
                s.refused.fetch_add(1);
                SetLastError(ERROR_ACCESS_DENIED);
                return INVALID_HANDLE_VALUE;
            }
            s.redirected.fetch_add(1);
            return s.create(scratch.c_str(), access, share, security, disposition, flags, model);
        }
    }
    return s.create(name, access, share, security, disposition, flags, model);
}

inline BOOL WINAPI hk_move(LPCWSTR from, LPCWSTR to) {
    State& s = state();
    const bool save_from = is_save(from), save_to = is_save(to);
    if ((save_from || save_to) && s.armed.load(std::memory_order_acquire)) {
        std::wstring a = from ? from : L"", b = to ? to : L"";
        if ((save_from && !scratch_for(from, true, &a)) || (save_to && !scratch_for(to, false, &b))) {
            s.refused.fetch_add(1);
            SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        s.redirected.fetch_add(1);
        return s.move(a.c_str(), b.c_str());
    }
    return s.move(from, to);
}

inline BOOL WINAPI hk_delete(LPCWSTR name) {
    State& s = state();
    if (is_save(name) && s.armed.load(std::memory_order_acquire)) {
        std::wstring scratch;
        if (!scratch_for(name, false, &scratch)) {
            s.refused.fetch_add(1);
            SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        s.redirected.fetch_add(1);
        // The game is told its delete went through whether or not a scratch file was there to delete: to the game the
        // save is gone, and the real one stays.
        s.del(scratch.c_str());
        return TRUE;
    }
    return s.del(name);
}

// ---------------------------------------------------------------- arming
// True once the system's functions are known (the hooks are in).
inline bool ready() {
    const State& s = state();
    return s.create && s.move && s.del;
}

inline bool armed() { return state().armed.load(std::memory_order_acquire); }

// From here on the game's writes of its save go to the scratch file. False without the hooks.
inline bool arm() {
    State& s = state();
    if (!ready()) return false;
    if (s.armed.load()) return true;
    {
        std::lock_guard<std::mutex> lock(s.lock);
        s.entries.clear();
    }
    s.redirected.store(0);
    s.refused.store(0);
    s.armed.store(true, std::memory_order_release);
    return true;
}

// The vault is put away (the title screen): the real save is the game's again. Each real file is checked against
// what it was at the first redirected call; one that changed is set aside and its copy put back. The scratch files
// are deleted; the copies stay until the next free play replaces them.
inline Report disarm() {
    State& s = state();
    Report r;
    if (!s.armed.exchange(false)) return r;
    r.redirected = s.redirected.load();
    r.refused = s.refused.load();
    std::lock_guard<std::mutex> lock(s.lock);
    for (const Entry& e : s.entries) {
        ++r.files;
        uint64_t size = 0, hash = 0;
        const bool there = exists(e.path);
        const bool same = there == e.existed && (!there || (fingerprint(e.path, &size, &hash) && size == e.size &&
                                                              hash == e.hash));
        if (!same) {
            ++r.changed;
            const std::wstring changed = e.path + kChangedSuffix, copy = e.path + kCopySuffix;
            bool aside = true;
            if (there) {
                s.del(changed.c_str());
                aside = s.move(e.path.c_str(), changed.c_str()) != 0;
            }
            // Only over a file that is out of the way: never a copy on top of a save that could not be set aside.
            const bool back = aside && e.existed && e.copy && CopyFileW(copy.c_str(), e.path.c_str(), TRUE) != 0;
            if (back) ++r.restored;
            note_locked(s, "THE SAVE FILE CHANGED DURING FREE PLAY: " + narrow(e.path) +
                               (there ? (aside ? " was set aside as " + narrow(changed) : " could not be set aside")
                                      : std::string(" is gone")) +
                               (back ? ", and the copy kept when free play began was put back"
                                     : e.existed ? ", and the copy kept when free play began is " + narrow(copy)
                                                 : std::string(" (there was none before free play)")));
        }
        const std::wstring scratch = e.path + kScratchSuffix;
        if (exists(scratch)) s.del(scratch.c_str());
    }
    s.entries.clear();
    return r;
}

}  // namespace coop::vault
