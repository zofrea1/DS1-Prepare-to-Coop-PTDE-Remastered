// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// PrepareToCoop-<game>.exe: starts the game with Prepare to Co-op, for the editions that load as the game's own dinput8.dll. The DLL
// lies beside the game's program and is loaded at every start; whether it brings the co-op is said by an environment variable
// (startmode.h), and this is what sets it. Nothing is written into the game's process and no file is changed.
//
// One source for every game (kGames); the build says which one with PTC_LAUNCH_GAME. (Elden Ring's launcher is another program:
// it loads its DLL into the game itself.)
//
//   PrepareToCoop-DS3.exe [--game PATH] [--result FILE]
//     --game     the game's program or its folder. Without it: beside this file, one folder up, then where Steam has it.
//     --result   for scripts: no box; FILE gets one line, "started PID" or "failed WHY".
//
// The game is not started when the co-op's DLL is not beside it: it would run without the co-op, and online.
#include "startmode.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "version.lib")

namespace {

struct Game {
    const wchar_t* id;         // PTC_LAUNCH_GAME
    const wchar_t* name;
    const wchar_t* program;
    const wchar_t* folder;     // the program's folder within the game's Steam folder ("": that itself)
    const wchar_t* app;        // the Steam app
    const wchar_t* launcher;   // this file
    const wchar_t* dll_is;     // the InternalName in the resources of the co-op's dinput8.dll
    // SteamGameId is set as well. Not where the co-op reads from it whose the Steam overlay in the game is: one that Steam itself
    // gave (this launcher added to the library) is passed on, and without one the overlay is the co-op's own.
    bool game_id;
};
constexpr Game kGames[] = {
    {L"DS3", L"Dark Souls III", L"DarkSoulsIII.exe", L"Game", L"374320", L"PrepareToCoop-DS3.exe", L"Prepare-to-Coop-DS3", true},
    {L"DSR", L"Dark Souls: Remastered", L"DarkSoulsRemastered.exe", L"", L"570940", L"PrepareToCoop-DSR.exe", L"Prepare-to-Coop-Remastered", false},
};

#ifndef PTC_LAUNCH_GAME
#error "PTC_LAUNCH_GAME: the game's id in kGames, a wide string"
#endif
constexpr bool same(const wchar_t* a, const wchar_t* b) {
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}
constexpr int index_of(const wchar_t* id) {
    for (int i = 0; i < static_cast<int>(sizeof(kGames) / sizeof(kGames[0])); ++i) {
        if (same(kGames[i].id, id)) return i;
    }
    return -1;
}
static_assert(index_of(PTC_LAUNCH_GAME) >= 0, "PTC_LAUNCH_GAME is none of kGames");
constexpr const Game& kGame = kGames[index_of(PTC_LAUNCH_GAME)];

std::wstring g_result;  // --result

void write_result(const std::wstring& line) {
    if (g_result.empty()) return;
    const HANDLE f = CreateFileW(g_result.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string bytes(line.size() * 3 + 1, '\0');
    const int n = WideCharToMultiByte(CP_UTF8, 0, line.data(), static_cast<int>(line.size()), &bytes[0], static_cast<int>(bytes.size()),
                                      nullptr, nullptr);
    DWORD wrote = 0;
    WriteFile(f, bytes.data(), static_cast<DWORD>(n > 0 ? n : 0), &wrote, nullptr);
    CloseHandle(f);
}

// The end of a start that did not come about. `why`: one sentence without its full stop; `fix`: what the player does.
int fail(const std::wstring& why, const std::wstring& fix) {
    if (!g_result.empty()) {
        write_result(L"failed " + why + L"\n");
        return 1;
    }
    const std::wstring text = std::wstring(kGame.name) + L" was not started.\n\nWhy: " + why + L"." + (fix.empty() ? L"" : L"\n\n" + fix + L".");
    MessageBoxW(nullptr, text.c_str(), L"Prepare to Co-op", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    return 1;
}

bool is_file(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring folder_of(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

std::wstring full_path(const std::wstring& path) {
    std::wstring out(32768, L'\0');
    const DWORD n = GetFullPathNameW(path.c_str(), static_cast<DWORD>(out.size()), &out[0], nullptr);
    out.resize(n && n < out.size() ? n : 0);
    return out.empty() ? path : out;
}

std::wstring self_path() {
    std::wstring out(32768, L'\0');
    out.resize(GetModuleFileNameW(nullptr, &out[0], static_cast<DWORD>(out.size())));
    return out;
}

// Where Steam has installed the game: its entry in Windows' list of programs.
std::wstring steam_install() {
    const std::wstring name = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App ") + kGame.app;
    for (const REGSAM view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, name.c_str(), 0, KEY_QUERY_VALUE | view, &key) != ERROR_SUCCESS) continue;
        wchar_t path[1024] = {};
        DWORD size = sizeof(path) - sizeof(wchar_t), type = 0;
        const bool ok = RegQueryValueExW(key, L"InstallLocation", nullptr, &type, reinterpret_cast<BYTE*>(path), &size) == ERROR_SUCCESS &&
                        type == REG_SZ;
        RegCloseKey(key);
        if (ok && path[0]) return path;
    }
    return {};
}

std::wstring find_game(const std::wstring& asked, const std::wstring& own_folder) {
    const std::wstring program = std::wstring(L"\\") + kGame.program;
    if (!asked.empty()) {
        const std::wstring p = full_path(asked);
        if (is_file(p)) return _wcsicmp(p.c_str() + p.find_last_of(L"\\/") + 1, kGame.program) == 0 ? p : L"";
        return is_file(p + program) ? p + program : L"";
    }
    std::vector<std::wstring> folders = {own_folder, own_folder + L"\\.."};
    const std::wstring steam = steam_install();
    if (!steam.empty()) folders.push_back(*kGame.folder ? steam + L"\\" + kGame.folder : steam);
    for (const std::wstring& folder : folders) {
        if (is_file(folder + program)) return full_path(folder + program);
    }
    return {};
}

// The InternalName in a file's version resource; "" when it has none.
std::wstring internal_name(const std::wstring& path) {
    DWORD unused = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &unused);
    std::vector<BYTE> data(size);
    wchar_t* name = nullptr;
    UINT chars = 0;
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\StringFileInfo\\040904B0\\InternalName", reinterpret_cast<void**>(&name), &chars) || !name) {
        return {};
    }
    return name;
}

bool process_runs(const wchar_t* name) {
    bool runs = false;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof(e);
    for (BOOL ok = Process32FirstW(snap, &e); ok && !runs; ok = Process32NextW(snap, &e)) runs = _wcsicmp(e.szExeFile, name) == 0;
    CloseHandle(snap);
    return runs;
}

int start(const std::wstring& game) {
    SetEnvironmentVariableW(startmode::kVariable, L"1");
    // As Steam would have it. SteamAppId also keeps the game's SteamAPI_RestartAppIfNecessary from asking Steam to start it
    // anew: that start would come from Steam, without the variable.
    SetEnvironmentVariableW(L"SteamAppId", kGame.app);
    if (kGame.game_id) SetEnvironmentVariableW(L"SteamGameId", kGame.app);
    std::wstring command = L"\"" + game + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(game.c_str(), &command[0], nullptr, nullptr, FALSE, 0, nullptr, folder_of(game).c_str(), &si, &pi)) {
        const DWORD error = GetLastError();
        return fail(std::wstring(L"Windows could not start ") + kGame.program + L" (error " + std::to_wstring(error) + L")",
                    error == ERROR_ELEVATION_REQUIRED ? std::wstring(L"Windows is set to run ") + kGame.program +
                                                            L" as administrator: turn that off in its Properties > Compatibility"
                                                      : L"");
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    write_result(L"started " + std::to_wstring(pi.dwProcessId) + L"\n");
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    std::wstring asked;
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i) {
            if (_wcsicmp(argv[i], L"--game") == 0) {
                asked = argv[++i];
            } else if (_wcsicmp(argv[i], L"--result") == 0) {
                g_result = argv[++i];
            }
        }
        LocalFree(argv);
    }
    const std::wstring program = kGame.program, launcher = kGame.launcher;
    const std::wstring game = find_game(asked, folder_of(self_path()));
    if (game.empty()) {
        return fail(program + L" was not found", L"Put all files of the download into the game's folder, beside " + program +
                                                     L", and start " + launcher + L" there");
    }
    const std::wstring dll = folder_of(game) + L"\\dinput8.dll";
    if (!is_file(dll)) {
        return fail(L"dinput8.dll of Prepare to Co-op is not beside " + program,
                    L"Put all files of the download into the game's folder. If the file was there before, a virus scanner may have taken it");
    }
    if (internal_name(dll) != kGame.dll_is) {
        return fail(L"the dinput8.dll beside " + program + L" is not Prepare to Co-op's for " + kGame.name,
                    L"Another mod brought it. Only one file of that name can be there: copy Prepare to Co-op's over it to play co-op");
    }
    if (process_runs(kGame.program)) {
        return fail(std::wstring(kGame.name) + L" is running already, and only one copy of it can run at a time",
                    L"Close it first, then start " + launcher + L". If it has no window, end " + program + L" in the Task Manager");
    }
    return start(game);
}
