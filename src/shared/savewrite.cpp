// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "savewrite.h"

#include "lang.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace savewrite {
namespace {

bool is_folder(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

}  // namespace

Verdict test(const std::wstring& folder) {
    Verdict v;
    v.folder = folder;
    while (!is_folder(v.folder)) {
        const size_t cut = v.folder.find_last_of(L"\\/");
        if (cut == std::wstring::npos || cut < 3) {  // (not even the drive: nothing that we could tell the player about a guard)
            v.ok = false, v.error = ERROR_PATH_NOT_FOUND;
            return v;
        }
        v.folder.resize(cut);
    }
    const std::wstring file = v.folder + L"\\PrepareToCoop.write-test";
    const HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    DWORD put = 0;
    v.ok = f != INVALID_HANDLE_VALUE && WriteFile(f, "", 1, &put, nullptr) && put == 1;
    if (!v.ok) v.error = GetLastError();
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    v.guarded = !v.ok && (v.error == ERROR_FILE_NOT_FOUND || v.error == ERROR_ACCESS_DENIED);
    return v;
}

std::string why(const Verdict& v) {
    if (v.ok) return "the game can write there";
    const std::string number = " (error " + std::to_string(v.error) + ")";
    if (!v.guarded) return "Windows could not make a file there" + number;
    return "the folder is there and no file can be made in it" + number + ": Windows' Controlled folder access, or another program that guards it";
}

std::wstring message(const Verdict& v, const wchar_t* program) {
    std::wstring text = tr(L"Windows does not let the game save. Nothing you play now would be kept. The characters you have are safe.");
    text += L"\n\n";
    if (v.guarded) {
        text += tr(L"This is usually Windows' Controlled folder access. Open Windows Security, then Virus & threat protection, Ransomware "
                   L"protection, Allow an app through Controlled folder access. Add this file from the game's folder, then start the game again:");
        text += L"\n\n" + std::wstring(program) + L"\n\n";
        text += tr(L"Another antivirus program can do the same.");
    } else {
        text += tr(L"Is the drive full, or is your Documents folder on a drive that is not connected?");
    }
    return text + L"\n\n(" + tr(L"Windows error") + L" " + std::to_wstring(v.error) + L")";
}

}  // namespace savewrite
