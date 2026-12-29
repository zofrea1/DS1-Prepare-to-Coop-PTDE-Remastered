// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "saveimport.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cwchar>

namespace saveimport {
namespace {

constexpr const wchar_t* kNormal = L"sl2";
constexpr const wchar_t* kSeamless = L"co2";
constexpr uint64_t kMostBytes = 256ull << 20;  // the games' saves have 4 to 28 MB

std::wstring path_of(const Place& p, const std::wstring& ending) { return p.folder + L"\\" + p.name + L"." + ending; }

std::string error_text(DWORD error) { return " (error " + std::to_string(error) + ")"; }

// Whether there is anything under that name. An answer Windows does not give counts as yes.
bool there(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const DWORD error = GetLastError();
    return error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND;
}

// The co-op's save, the game's backup of it (.bak) and the mod's copies (.copy1, .copy2 ...).
bool own_there(const Place& p) {
    const std::wstring own = path_of(p, p.own);
    if (there(own) || there(own + L".bak")) return true;
    WIN32_FIND_DATAW f{};
    const HANDLE find = FindFirstFileW((own + L".copy*").c_str(), &f);
    if (find == INVALID_HANDLE_VALUE) return false;
    const size_t from = p.name.size() + 1 + p.own.size() + 5;
    bool found = false;
    do {
        const std::wstring number = std::wstring(f.cFileName).substr(std::min(std::wcslen(f.cFileName), from));
        found = !number.empty() && std::all_of(number.begin(), number.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
    } while (!found && FindNextFileW(find, &f));
    FindClose(find);
    return found;
}

// Opened for reading alone, and shared with everybody.
bool read(const std::wstring& path, std::vector<uint8_t>* bytes, DWORD* error) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        *error = GetLastError();
        return false;
    }
    LARGE_INTEGER size{};
    DWORD got = 0;
    bool ok = GetFileSizeEx(f, &size) != 0;
    if (ok && static_cast<uint64_t>(size.QuadPart) > kMostBytes) {
        ok = false;
        SetLastError(ERROR_FILE_TOO_LARGE);
    }
    if (ok) {
        bytes->resize(static_cast<size_t>(size.QuadPart));
        ok = bytes->empty() || (ReadFile(f, bytes->data(), static_cast<DWORD>(bytes->size()), &got, nullptr) && got == bytes->size());
    }
    if (!ok) *error = GetLastError();
    CloseHandle(f);
    return ok;
}

Save state_of(const std::wstring& path, WholeFn whole, std::string* why, std::vector<uint8_t>* bytes) {
    DWORD error = 0;
    if (!read(path, bytes, &error)) {
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return Save::none;
        *why = "it cannot be read" + error_text(error);
        return Save::unusable;
    }
    return whole(*bytes, why) ? Save::whole : Save::unusable;
}

// The co-op shares one of the other two (SaveFileExtension = sl2): there is nothing to bring along, and copy() would refuse.
bool shares(const Place& p) {
    return p.own.empty() || _wcsicmp(p.own.c_str(), kNormal) == 0 || _wcsicmp(p.own.c_str(), kSeamless) == 0;
}

}  // namespace

Found look(const Place& place, WholeFn whole) {
    Found f;
    f.own = shares(place) || own_there(place);
    if (f.own) return f;
    std::vector<uint8_t> bytes;
    f.normal = state_of(path_of(place, kNormal), whole, &f.normal_why, &bytes);
    f.seamless = state_of(path_of(place, kSeamless), whole, &f.seamless_why, &bytes);
    return f;
}

bool copy(const Place& place, Kind kind, WholeFn whole, std::string* why) {
    if (shares(place)) return *why = "the co-op's save has no ending of its own", false;
    if (own_there(place)) return *why = "the co-op has a save already", false;
    std::vector<uint8_t> bytes, back;
    std::string what;
    const Save state = state_of(path_of(place, kind == Kind::normal ? kNormal : kSeamless), whole, &what, &bytes);
    if (state != Save::whole) return *why = state == Save::none ? "the save to copy is gone" : "the save to copy is not whole: " + what, false;

    const std::wstring target = path_of(place, place.own), temporary = target + L".import";
    const HANDLE f = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return *why = "the copy could not be written" + error_text(GetLastError()), false;
    DWORD put = 0;
    const bool written = WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &put, nullptr) && put == bytes.size() && FlushFileBuffers(f);
    DWORD error = written ? 0 : GetLastError();
    CloseHandle(f);
    if (!written) {
        *why = "the copy could not be written" + error_text(error);
    } else if (!read(temporary, &back, &error)) {
        *why = "the copy could not be read back" + error_text(error);
    } else if (back != bytes) {
        *why = "the copy is not what was read";
    } else if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {  // (never over a file)
        *why = "the copy could not take its name" + error_text(GetLastError());
    } else {
        return true;
    }
    DeleteFileW(temporary.c_str());
    return false;
}

}  // namespace saveimport
