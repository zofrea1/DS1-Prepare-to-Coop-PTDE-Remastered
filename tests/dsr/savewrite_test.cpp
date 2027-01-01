// SPDX-License-Identifier: GPL-3.0-or-later
// src/shared/savewrite.cpp: is it seen that the game cannot save, and is nothing left behind?
#include "lang.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
DWORD g_refuse = 0;  // as a program that guards the folder would answer
HANDLE WINAPI test_create(const wchar_t* path, DWORD access, DWORD share, SECURITY_ATTRIBUTES* s, DWORD how, DWORD flags, HANDLE t) {
    if (g_refuse) return SetLastError(g_refuse), INVALID_HANDLE_VALUE;
    return CreateFileW(path, access, share, s, how, flags, t);
}
}  // namespace
#define CreateFileW test_create
#include "shared/savewrite.cpp"
#undef CreateFileW

const wchar_t* tr(const wchar_t* text) { return text; }

int main() {
    int checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* what) {
        ++checks;
        if (!ok) ++failed, std::printf("FAILED: %s\n", what);
    };
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring root = std::wstring(temp) + L"ptc-savewrite-test-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(root.c_str(), nullptr);
    const auto empty = [&] {
        WIN32_FIND_DATAW d;
        const HANDLE f = FindFirstFileW((root + L"\\*").c_str(), &d);
        bool any = false;
        do any |= wcscmp(d.cFileName, L".") != 0 && wcscmp(d.cFileName, L"..") != 0;
        while (FindNextFileW(f, &d));
        FindClose(f);
        return !any;
    };
    savewrite::Verdict v = savewrite::test(root);
    check(v.ok && v.folder == root && empty(), "a folder that can be written to, and nothing is left in it");
    v = savewrite::test(root + L"\\NBGI\\DARK SOULS REMASTERED\\12345");
    check(v.ok && v.folder == root && empty(), "a new player: the nearest folder that is there, and none is made");
    g_refuse = ERROR_FILE_NOT_FOUND;
    v = savewrite::test(root);
    check(!v.ok && v.guarded && v.error == 2, "'not found' in a folder that is there: guarded (the player's log of 2027-01-01)");
    const std::wstring text = savewrite::message(v, L"DarkSoulsRemastered.exe");
    check(text.find(L"Controlled folder access") != text.npos && text.find(L"DarkSoulsRemastered.exe") != text.npos, "the message names the switch and the file");
    check(savewrite::why(v).find("savewrite-test") == std::string::npos, "the log does not get the folder");
    g_refuse = ERROR_DISK_FULL;
    v = savewrite::test(root);
    check(!v.ok && !v.guarded, "a full drive is not a guard");
    check(savewrite::message(v, L"x.exe").find(L"Controlled") == std::wstring::npos, "and its message does not send anybody to Windows Security");
    g_refuse = 0;
    _wsystem((L"icacls \"" + root + L"\" /deny *S-1-1-0:(WD) >nul").c_str());
    v = savewrite::test(root);
    check(!v.ok && v.guarded && v.error == ERROR_ACCESS_DENIED, "a folder without the right to write");
    _wsystem((L"icacls \"" + root + L"\" /remove:d *S-1-1-0 >nul").c_str());
    check(savewrite::test(root).ok, "and with it again");
    check(!savewrite::test(L"\\\\?\\Q9:\\no\\such").ok, "no such drive");
    check(!savewrite::test(L"").ok, "no folder at all");
    RemoveDirectoryW(root.c_str());
    std::printf("savewrite_test: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
