// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "cutoff.h"

#include "hook.h"
#include "startlog.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

namespace coop::cutoff {

namespace {

const char* g_why = "";
std::atomic<int> g_lookups{0};
std::atomic<int> g_logins{0};
// Set once install_before_neuter has passed every check (RC2 review): until then the name lookup hooks refuse nothing,
// so a check that fails after some hooks landed leaves the game plain Remastered (the Steam app is set last too).
std::atomic<bool> g_armed{false};

// ------------------------------------------------------------------ 2. name lookups
// Refused: any FromSoftware name, and the .invalid names (RFC 6761: never resolve) the login is pointed at below.
bool refused(const char* name) {
    if (!name || !g_armed.load()) return false;
    char low[256];
    size_t n = 0;
    for (; name[n] && n + 1 < sizeof(low); ++n) {
        const char c = name[n];
        low[n] = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    low[n] = 0;
    if (std::strstr(low, "fromsoft")) return true;
    return n >= 8 && std::strcmp(low + n - 8, ".invalid") == 0;
}

bool refused(const wchar_t* name) {
    if (!name) return false;
    char narrow[256];
    size_t n = 0;
    for (; name[n] && n + 1 < sizeof(narrow); ++n) narrow[n] = name[n] < 0x80 ? static_cast<char>(name[n]) : '?';
    narrow[n] = 0;
    return refused(narrow);
}

void note_lookup(const char* api, const char* name) {
    const int n = ++g_lookups;
    if (n <= 200 || n % 100 == 0) {
        startlog::info("[coop] FromSoftware server cut-off: refused the name lookup of %s (%s; %d refused so far)", name,
                       api, n);
    }
}

void note_lookup(const char* api, const wchar_t* name) {
    char narrow[256];
    WideCharToMultiByte(CP_UTF8, 0, name, -1, narrow, sizeof(narrow), nullptr, nullptr);
    note_lookup(api, narrow);
}

using GetAddrInfoAFn = INT(WSAAPI*)(PCSTR, PCSTR, const ADDRINFOA*, PADDRINFOA*);
using GetAddrInfoWFn = INT(WSAAPI*)(PCWSTR, PCWSTR, const ADDRINFOW*, PADDRINFOW*);
using GetAddrInfoExAFn = INT(WSAAPI*)(PCSTR, PCSTR, DWORD, LPGUID, const ADDRINFOEXA*, PADDRINFOEXA*, timeval*,
                                      LPOVERLAPPED, LPLOOKUPSERVICE_COMPLETION_ROUTINE, LPHANDLE);
using GetAddrInfoExWFn = INT(WSAAPI*)(PCWSTR, PCWSTR, DWORD, LPGUID, const ADDRINFOEXW*, PADDRINFOEXW*, timeval*,
                                      LPOVERLAPPED, LPLOOKUPSERVICE_COMPLETION_ROUTINE, LPHANDLE);
using GetHostByNameFn = hostent*(WSAAPI*)(const char*);
GetAddrInfoAFn g_getaddrinfo = nullptr;
GetAddrInfoWFn g_getaddrinfo_w = nullptr;
GetAddrInfoExAFn g_getaddrinfo_ex_a = nullptr;
GetAddrInfoExWFn g_getaddrinfo_ex_w = nullptr;
GetHostByNameFn g_gethostbyname = nullptr;

INT WSAAPI hk_getaddrinfo(PCSTR node, PCSTR service, const ADDRINFOA* hints, PADDRINFOA* result) {
    if (refused(node)) {
        note_lookup("getaddrinfo", node);
        if (result) *result = nullptr;
        WSASetLastError(WSAHOST_NOT_FOUND);
        return WSAHOST_NOT_FOUND;
    }
    return g_getaddrinfo(node, service, hints, result);
}

INT WSAAPI hk_getaddrinfo_w(PCWSTR node, PCWSTR service, const ADDRINFOW* hints, PADDRINFOW* result) {
    if (refused(node)) {
        note_lookup("GetAddrInfoW", node);
        if (result) *result = nullptr;
        WSASetLastError(WSAHOST_NOT_FOUND);
        return WSAHOST_NOT_FOUND;
    }
    return g_getaddrinfo_w(node, service, hints, result);
}

INT WSAAPI hk_getaddrinfo_ex_a(PCSTR name, PCSTR service, DWORD ns, LPGUID id, const ADDRINFOEXA* hints,
                               PADDRINFOEXA* result, timeval* timeout, LPOVERLAPPED ov,
                               LPLOOKUPSERVICE_COMPLETION_ROUTINE done, LPHANDLE handle) {
    if (refused(name)) {
        note_lookup("GetAddrInfoExA", name);
        if (result) *result = nullptr;
        WSASetLastError(WSAHOST_NOT_FOUND);
        return WSAHOST_NOT_FOUND;
    }
    return g_getaddrinfo_ex_a(name, service, ns, id, hints, result, timeout, ov, done, handle);
}

INT WSAAPI hk_getaddrinfo_ex_w(PCWSTR name, PCWSTR service, DWORD ns, LPGUID id, const ADDRINFOEXW* hints,
                               PADDRINFOEXW* result, timeval* timeout, LPOVERLAPPED ov,
                               LPLOOKUPSERVICE_COMPLETION_ROUTINE done, LPHANDLE handle) {
    if (refused(name)) {
        note_lookup("GetAddrInfoExW", name);
        if (result) *result = nullptr;
        WSASetLastError(WSAHOST_NOT_FOUND);
        return WSAHOST_NOT_FOUND;
    }
    return g_getaddrinfo_ex_w(name, service, ns, id, hints, result, timeout, ov, done, handle);
}

hostent* WSAAPI hk_gethostbyname(const char* name) {
    if (refused(name)) {
        note_lookup("gethostbyname", name);
        WSASetLastError(WSAHOST_NOT_FOUND);
        return nullptr;
    }
    return g_gethostbyname(name);
}

// A function ws2_32.dll does not export cannot be called by anything in the process (an import of it would have kept
// the game from starting, and GetProcAddress finds nothing), so there is nothing to refuse there: it is noted and
// skipped. Wine/Proton's ws2_32.dll (the Steam Deck) has no GetAddrInfoExA, and this kept Prepare to Co-op off there.
// A function that exists and cannot be hooked still keeps Prepare to Co-op off.
char g_absent[160] = {};
int g_hooked = 0;

template <typename Fn>
bool hook_export(HMODULE dll, const char* name, void* hook, Fn* original) {
    const auto at = reinterpret_cast<uintptr_t>(GetProcAddress(dll, name));
    if (!at) {
        if (g_absent[0]) strncat_s(g_absent, ", ", _TRUNCATE);
        strncat_s(g_absent, name, _TRUNCATE);
        return true;
    }
    // System code: its bytes differ between Windows builds, so none are expected; SafetyHook decodes the instructions
    // it moves and refuses what it cannot move.
    void* trampoline = detour_abs(at, nullptr, 0, hook);
    if (!trampoline) {
        static char why[200];
        std::snprintf(why, sizeof(why), "ws2_32.dll's %s could not be hooked (%s)", name, last_error());
        g_why = why;
        return false;
    }
    *original = reinterpret_cast<Fn>(trampoline);
    ++g_hooked;
    return true;
}

// ------------------------------------------------------------------ 3./4. the game's login
// The login request (0x7FE2C0) asks 0x7F67C0(this, std::string* out) for its server's address: the plain one,
// "tcp://fhd-steam-prod.fromsoftware-game.net:10901" (0x7FEE40, string at 0x1403C18), or, with this+0x1CC set, one
// Arxan's encrypted code makes (0x7FBA00). It then connects (0x7FCC90). The replacement builds the string as 0x7FEE40
// does (empty std::string, then the game's assign 0x10DF50(str, text, length), so the game's allocator owns the text
// and frees it) with an address that cannot resolve: the login fails as with no network, and the game takes its own
// offline path.
constexpr uintptr_t kServerAddress = 0x7F67C0;
constexpr uintptr_t kLoginCall = 0x7FE327;  // call 0x7F67C0 in the login request 0x7FE2C0
constexpr uintptr_t kStringAssign = 0x10DF50;
constexpr uintptr_t kPlainAddress = 0x1403C18;
// push rbx ; sub rsp,30h ; cmp byte ptr [rcx+1CCh],0 ; mov rbx,rdx ; mov dword ptr [rsp+20h],0
const uint8_t kServerAddressHead[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x80, 0xB9, 0xCC, 0x01, 0x00, 0x00,
                                      0x00, 0x48, 0x8B, 0xDA, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00};
// mov [rsp+8],rbx ; mov [rsp+10h],rsi ; push rdi ; sub rsp,20h ; mov rdi,r8 ; mov rsi,rdx ; mov rbx,rcx
const uint8_t kAssignHead[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                               0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF8, 0x48, 0x8B, 0xF2, 0x48, 0x8B, 0xD9};
const char kPlainText[] = "tcp://fhd-steam-prod.fromsoftware-game.net:10901";
const char kBlocked[] = "tcp://fromsoftware-login-blocked.invalid:10901";

using AssignFn = void* (*)(void* str, const char* text, size_t length);

bool login_code_matches() {
    uint8_t call[5] = {};
    if (!read(image() + kLoginCall, call, sizeof(call)) || call[0] != 0xE8) return false;
    int32_t rel = 0;
    std::memcpy(&rel, call + 1, 4);
    if (kLoginCall + 5 + static_cast<intptr_t>(rel) != kServerAddress) return false;
    return bytes_match(kServerAddress, kServerAddressHead, sizeof(kServerAddressHead)) &&
           bytes_match(kStringAssign, kAssignHead, sizeof(kAssignHead)) &&
           bytes_match(kPlainAddress, kPlainText, sizeof(kPlainText));
}

void* hk_server_address(void* /*login*/, void* out) {
    const int n = ++g_logins;
    // std::string (MSVC): text or buffer +0, size +0x10, capacity +0x18; empty as 0x7FEE40 makes it.
    auto* s = static_cast<uint8_t*>(out);
    const uint64_t size = 0, capacity = 15;
    std::memcpy(s + 0x10, &size, 8);
    std::memcpy(s + 0x18, &capacity, 8);
    s[0] = 0;
    reinterpret_cast<AssignFn>(image() + kStringAssign)(out, kBlocked, sizeof(kBlocked) - 1);
    startlog::info("[coop] FromSoftware server cut-off: blocked the game's login to FromSoftware's server (attempt %d; "
                   "its address is now %s)", n, kBlocked);
    return out;
}

// ------------------------------------------------------------------ 5. no login at boot (D64)
// The boot flow is a step machine (constructor 0x801990) that runs table[step](flow) from a table at 0x1C8B080, filled
// by a static initializer (0x371B0) during the CRT's start-up. Step 45 (0x803D80) decides whether to log in: with
// the launch setting (network options +0x3F) at Start Offline it calls 0x2CB0C0(0) (GameMan+0xB7D, the game's
// online flag, read through 0x2CB0E0 by ~40 sites: the title menu, item use, talk, the session's event handler
// 0x50E472, the Lua environment ...), clears byte +0xA of [0x1C8A9A0] and goes to step 0x3B; otherwise it goes to the
// login (0x2E). The login's failure paths (0x8046C0, 0x80482E, 0x8048E4: the dialog's Cancel) make the same three
// writes, so the game the co-op has always run in after Cancel is this offline state. Here the launch setting is put
// at Start Offline before the game's step 45 runs, as the FPS Unlock's StartOffline does: the game takes its own
// offline path, with no login task and nothing sent. The setting lives in the co-op's own save (.ptc), and the
// Network settings menu shows it.
// Every offline start then shows "Game will start in offline mode." (step 0x3C sends it to step 0x3F, 0x804C60:
// message 0xC545, one button; step 0x40 waits for the title menu (0x681EA0) and the dialog, then sets flow+0xC0 = 1
// and goes to the title, 0xA). The FPS Unlock's StartOffline shows it too. PTDE shows nothing: here step 0x3F is
// replaced by step 0x40's outcome without the dialog.
// The login's success path (0x8049A0: 1, 1, 0x3B) answered locally was tried (2026-12-01) and rejected: the game
// then finds it has no server connection once in the world ("The connection to the DARK SOULS: REMASTERED game
// server was lost. Returning to Title Menu.").
constexpr uintptr_t kLaunchStepSlot = 0x1C8B1E8;  // table entry 45
constexpr uintptr_t kLaunchStep = 0x803D80;
constexpr uintptr_t kSetOnline = 0x2CB0C0;
constexpr uintptr_t kNetworkOptions = 0x755D40;  // [[GameDataMan 0x1C8A530]+0x58]
constexpr size_t kLaunchSetting = 0x3F;          // 1 Start Online, 0 Start Offline
// push rbx ; sub rsp,20h ; mov rbx,rcx ; call 0x755D40 ; cmp byte ptr [rax+3Fh],0 ; jne +1F ; xor ecx,ecx ;
// call 0x2CB0C0 ; mov rax,[rip -> 0x1C8A9A0] ; mov byte ptr [rax+0Ah],0 ; mov dword ptr [rbx+10h],3Bh
const uint8_t kLaunchStepCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0xB2, 0x1F, 0xF5,
                                   0xFF, 0x80, 0x78, 0x3F, 0x00, 0x75, 0x1F, 0x33, 0xC9, 0xE8, 0x25, 0x73, 0xAC,
                                   0xFF, 0x48, 0x8B, 0x05, 0xFE, 0x6B, 0x48, 0x01, 0xC6, 0x40, 0x0A, 0x00, 0xC7,
                                   0x43, 0x10, 0x3B, 0x00, 0x00, 0x00};
constexpr uintptr_t kNoticeStepSlot = 0x1C8B278;  // table entry 0x3F
constexpr uintptr_t kNoticeStep = 0x804C60;
constexpr uintptr_t kNoticeWait = 0x804CC9;       // step 0x40: call 0x681EA0 (the title menu is free)
constexpr uintptr_t kMenuFree = 0x681EA0;
constexpr uintptr_t kNoticeClosed = 0x804CF6;     // step 0x40: mov dword [rbx+0C0h],1 ; mov dword [rbx+10h],0Ah
constexpr uintptr_t kSetTip = 0x692A50;           // step 0x3F's first call, with 0
// step 0x3F: push rbx ; sub rsp,50h ; mov rbx,rcx ; mov dword [rsp+60h],0 ; lea rcx,[rsp+60h] ; call 0x692A50 ;
// lea rcx,[rsp+20h] ; call 0x686BC0 ; xor r9d,r9d ; lea rcx,[rsp+20h] ; mov edx,0C545h ; lea r8d,[r9+1] ;
// call 0x686C20 ; lea rcx,[rsp+20h] ; call 0x686F30 ; mov dword [rbx+10h],40h ; add rsp,50h ; pop rbx ; ret
const uint8_t kNoticeStepCode[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0xD9, 0xC7, 0x44, 0x24, 0x60, 0x00, 0x00, 0x00, 0x00, 0x48,
    0x8D, 0x4C, 0x24, 0x60, 0xE8, 0xD5, 0xDD, 0xE8, 0xFF, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8, 0x3B, 0x1F, 0xE8,
    0xFF, 0x45, 0x33, 0xC9, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xBA, 0x45, 0xC5, 0x00, 0x00, 0x45, 0x8D, 0x41, 0x01,
    0xE8, 0x85, 0x1F, 0xE8, 0xFF, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8, 0x8B, 0x22, 0xE8, 0xFF, 0xC7, 0x43, 0x10,
    0x40, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x50, 0x5B, 0xC3};
const uint8_t kNoticeWaitCode[] = {0xE8, 0xD2, 0xD1, 0xE7, 0xFF, 0x84, 0xC0};  // call 0x681EA0 ; test al,al
const uint8_t kNoticeClosedCode[] = {0xC7, 0x83, 0xC0, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
                                     0xC7, 0x43, 0x10, 0x0A, 0x00, 0x00, 0x00};
// mov rax,[rip -> GameMan 0x1C74E08] ; mov byte ptr [rax+0B7Dh],cl ; ret
const uint8_t kSetOnlineCode[] = {0x48, 0x8B, 0x05, 0x41, 0x9D, 0x9A, 0x01, 0x88, 0x88, 0x7D, 0x0B, 0x00, 0x00, 0xC3};
// mov rax,[rip -> GameDataMan 0x1C8A530] ; mov rax,[rax+58h] ; ret
const uint8_t kNetworkOptionsCode[] = {0x48, 0x8B, 0x05, 0xE9, 0x47, 0x53, 0x01, 0x48, 0x8B, 0x40, 0x58, 0xC3};

std::atomic<int> g_launch_answered{0};

uint64_t hk_launch_step(void* flow) {
    uint8_t* options = reinterpret_cast<uint8_t* (*)()>(image() + kNetworkOptions)();
    const uint8_t was = options ? options[kLaunchSetting] : 0;
    if (options) options[kLaunchSetting] = 0;
    const uint64_t r = reinterpret_cast<uint64_t (*)(void*)>(image() + kLaunchStep)(flow);
    if (g_launch_answered.exchange(1) == 0) {
        startlog::info("[coop] FromSoftware server cut-off: the game starts offline without trying its login (launch "
                       "setting %s -> Start Offline; no dialog, nothing sent)", was ? "Start Online" : "Start Offline");
    }
    return r;
}

std::atomic<int> g_notice_skipped{0};

uint64_t hk_notice_step(void* flow) {
    int zero = 0;
    reinterpret_cast<void (*)(int*)>(image() + kSetTip)(&zero);
    if (!reinterpret_cast<bool (*)()>(image() + kMenuFree)()) return 0;  // step 0x40's wait: again next update
    auto* f = static_cast<uint8_t*>(flow);
    *reinterpret_cast<int*>(f + 0xC0) = 1;
    *reinterpret_cast<int*>(f + 0x10) = 0xA;
    if (g_notice_skipped.exchange(1) == 0) {
        startlog::info("[coop] FromSoftware server cut-off: \"Game will start in offline mode.\" not shown");
    }
    return 0;
}

bool swap_entry(uintptr_t slot_rva, void* expected, void* replacement) {
    auto** slot = reinterpret_cast<void**>(image() + slot_rva);
    if (*reinterpret_cast<void* volatile*>(slot) != expected) return false;
    DWORD old = 0, ignored = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(slot), replacement);
    VirtualProtect(slot, sizeof(void*), old, &ignored);
    return true;
}

DWORD WINAPI launch_step_thread(void*) {
    auto** slot = reinterpret_cast<void**>(image() + kLaunchStepSlot);
    void* const step = reinterpret_cast<void*>(image() + kLaunchStep);
    // The table is filled by a static initializer during the CRT's start-up, before the window exists; step 45 runs
    // only after the title screen's button. Wait for the entry, then swap it.
    for (int i = 0; i < 6000 && *reinterpret_cast<void* volatile*>(slot) != step; ++i) Sleep(10);
    if (*reinterpret_cast<void* volatile*>(slot) != step) {
        startlog::error("[coop] FromSoftware server cut-off: the boot flow's login step was not found (table entry "
                        "%p): the game will show its login dialog (the login itself stays blocked)", *slot);
        return 0;
    }
    if (!bytes_match(kLaunchStep, kLaunchStepCode, sizeof(kLaunchStepCode)) ||
        !bytes_match(kSetOnline, kSetOnlineCode, sizeof(kSetOnlineCode)) ||
        !bytes_match(kNetworkOptions, kNetworkOptionsCode, sizeof(kNetworkOptionsCode))) {
        startlog::error("[coop] FromSoftware server cut-off: the boot flow's login step is not the expected code: the "
                        "game will show its login dialog (the login itself stays blocked)");
        return 0;
    }
    if (!swap_entry(kLaunchStepSlot, step, reinterpret_cast<void*>(&hk_launch_step))) {
        startlog::error("[coop] FromSoftware server cut-off: the boot flow's table could not be written (%s)",
                        last_error());
        return 0;
    }
    startlog::info("[coop] FromSoftware server cut-off: no login at start-up (boot step 45, 0x803D80, goes offline "
                   "here)");
    if (!bytes_match(kNoticeStep, kNoticeStepCode, sizeof(kNoticeStepCode)) ||
        !bytes_match(kNoticeWait, kNoticeWaitCode, sizeof(kNoticeWaitCode)) ||
        !bytes_match(kNoticeClosed, kNoticeClosedCode, sizeof(kNoticeClosedCode)) ||
        !swap_entry(kNoticeStepSlot, reinterpret_cast<void*>(image() + kNoticeStep),
                    reinterpret_cast<void*>(&hk_notice_step))) {
        startlog::error("[coop] FromSoftware server cut-off: the offline notice's step (0x804C60) is not the expected "
                        "one: \"Game will start in offline mode.\" will show");
        return 0;
    }
    return 0;
}

// The five name lookups, once a run (asked again: the first answer). They refuse nothing until g_armed.
bool hook_names_now() {
    // ws2_32.dll is one of the game's imports and one of this DLL's (WSASetLastError, above), so the loader has it in
    // before any DllMain runs. This runs on the loader lock (attach, from DllMain), where LoadLibrary must not be called
    // (RC review, platform suggestion 1): not loaded, the cut-off refuses as for any other failure.
    HMODULE ws2 = GetModuleHandleW(L"ws2_32.dll");
    if (!ws2) {
        g_why = "ws2_32.dll is not loaded (the game and this DLL import it, so something is wrong with this install)";
        return false;
    }
    if (!hook_export(ws2, "getaddrinfo", reinterpret_cast<void*>(&hk_getaddrinfo), &g_getaddrinfo) ||
        !hook_export(ws2, "GetAddrInfoW", reinterpret_cast<void*>(&hk_getaddrinfo_w), &g_getaddrinfo_w) ||
        !hook_export(ws2, "GetAddrInfoExA", reinterpret_cast<void*>(&hk_getaddrinfo_ex_a), &g_getaddrinfo_ex_a) ||
        !hook_export(ws2, "GetAddrInfoExW", reinterpret_cast<void*>(&hk_getaddrinfo_ex_w), &g_getaddrinfo_ex_w) ||
        !hook_export(ws2, "gethostbyname", reinterpret_cast<void*>(&hk_gethostbyname), &g_gethostbyname)) {
        return false;
    }
    if (g_hooked == 0) {
        g_why = "no name lookup function of ws2_32.dll was found";
        return false;
    }
    startlog::info("[coop] FromSoftware server cut-off: name lookups of FromSoftware's hosts are refused "
                   "(getaddrinfo, GetAddrInfoW, GetAddrInfoExA, GetAddrInfoExW, gethostbyname)");
    if (g_absent[0]) {
        startlog::info("[coop] FromSoftware server cut-off: this ws2_32.dll has no %s (as under Wine/Proton): nothing "
                       "can call it, so there is nothing to refuse there",
                       g_absent);
    }
    return true;
}

bool hook_names() {
    static const bool all = hook_names_now();
    return all;
}

}  // namespace

void refuse_names() {
    const char* why = g_why;
    const bool all = hook_names();
    if (!all) startlog::error("[coop] FromSoftware server cut-off: %s", g_why);
    g_why = why;
    g_armed = true;
}

void install_launch_step() {
    if (HANDLE t = CreateThread(nullptr, 0, &launch_step_thread, nullptr, 0, nullptr)) CloseHandle(t);
}

// Steam's overlay reads the game's id once, as it is loaded, and Steam puts the controller layout of that game on the pad. In a
// start by Steam it is in the process before us and has Remastered's. Started by our launcher, or by the program itself, it came
// with SteamAPI_Init, after we had said Spacewar: the pad got Spacewar's layout, which has nothing but Spacewar's own actions, and
// was dead in the game (players' reports on 3.9.0; seen with a PS4 pad on 2027-01-01). So it is loaded here, as in Steam's start.
// Returns what was done, for the log.
const char* overlay_first(const wchar_t* given) {
    constexpr wchar_t kOverlay[] = L"GameOverlayRenderer64.dll";
    constexpr wchar_t kRemastered[] = L"570940";
    if (GetModuleHandleW(kOverlay)) return "Steam had loaded it";
    // Steam has started the game (the launcher sets no id): it had its say. Without an overlay it is off for this game, or there is none (Proton).
    if (given[0]) return "left to Steam, which started the game without it";
    constexpr wchar_t kActive[] = L"Software\\Valve\\Steam\\ActiveProcess";
    wchar_t path[MAX_PATH] = L"";
    DWORD size = sizeof(path), user = 0, user_size = sizeof(user);
    if (RegGetValueW(HKEY_CURRENT_USER, kActive, L"SteamClientDll64", RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS ||
        RegGetValueW(HKEY_CURRENT_USER, kActive, L"ActiveUser", RRF_RT_REG_DWORD, nullptr, &user, &user_size) != ERROR_SUCCESS || !user) {
        return "left to Steam: Steam does not run";
    }
    wchar_t* name = std::wcsrchr(path, L'\\');
    if (!name) return "left to Steam: its folder is not known";
    *name = 0;
    const std::wstring steam = path;
    // Who has turned the overlay off in Steam's settings gets none from us.
    if (HANDLE f = CreateFileW((steam + L"\\userdata\\" + std::to_wstring(user) + L"\\config\\localconfig.vdf").c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        f != INVALID_HANDLE_VALUE) {
        std::string text(GetFileSize(f, nullptr) & 0xFFFFFF, '\0');
        DWORD read = 0;
        if (!ReadFile(f, &text[0], static_cast<DWORD>(text.size()), &read, nullptr)) read = 0;
        CloseHandle(f);
        text.resize(read);
        constexpr char kSwitch[] = "\"EnableGameOverlay\"";
        size_t at = text.find(kSwitch);
        if (at != text.npos) at = text.find_first_not_of(" \t", at + sizeof(kSwitch) - 1);
        if (at != text.npos && text.compare(at, 3, "\"0\"") == 0) return "left to Steam: the overlay is off in Steam's settings";
    }
    SetEnvironmentVariableW(L"SteamGameId", kRemastered);
    SetEnvironmentVariableW(L"SteamOverlayGameId", kRemastered);
    if (LoadLibraryW((steam + L"\\" + kOverlay).c_str())) return "loaded by us, before the game goes on as Spacewar";
    SetEnvironmentVariableW(L"SteamGameId", nullptr);
    SetEnvironmentVariableW(L"SteamOverlayGameId", nullptr);
    return "left to Steam: it could not be loaded";
}

bool install_before_neuter(uint32_t app_id) {
    g_why = "";
    // 1. The Steam app, checked here and set last (4.): before the game starts Steam (SteamAPI_Init in WinMain).
    if (app_id == 0 || app_id == 570940) {
        g_why = "SteamAppId must be another app than Dark Souls Remastered's own (480, Spacewar)";
        return false;
    }
    // 2. Name lookups (refusing nothing until g_armed, below).
    if (!hook_names()) return false;
    // 3. The game's login code, read only (Arxan is still on).
    if (!login_code_matches()) {
        g_why = "the game's login code (0x7F67C0) is not the expected one: this is not the 1.03.1 executable";
        return false;
    }
    startlog::info("[coop] FromSoftware server cut-off: the game's login code is the expected one (0x7F67C0)");
    // 4. The Steam app last, once every check has passed: a failure above leaves the game on its own app.
    wchar_t id[16];
    _snwprintf_s(id, _TRUNCATE, L"%u", app_id);
    // The game id Steam started the game under is kept for steam.cpp (given_game_id): the overlay is that game's.
    {
        wchar_t given[32] = L"";
        GetEnvironmentVariableW(L"SteamGameId", given, 32);
        SetEnvironmentVariableW(L"PtcGivenGameId", given[0] ? given : L"0");
        const char* overlay = overlay_first(given);
        GetEnvironmentVariableW(L"SteamGameId", given, 32);  // the game's own now, when we loaded the overlay
        if (given[0]) SetEnvironmentVariableW(L"PtcGivenGameId", given);
        startlog::info("[coop] Steam's overlay, and with it the controller layout: %s (game id %ls)", overlay, given[0] ? given : L"none");
    }
    if (!SetEnvironmentVariableW(L"SteamAppId", id) || !SetEnvironmentVariableW(L"SteamGameId", id)) {
        SetEnvironmentVariableW(L"SteamAppId", nullptr);
        SetEnvironmentVariableW(L"SteamGameId", nullptr);
        g_why = "the Steam app id could not be set";
        return false;
    }
    wchar_t check[16] = {};
    GetEnvironmentVariableW(L"SteamAppId", check, 16);
    startlog::info("[coop] FromSoftware server cut-off: Steam app %ls (SteamAppId and SteamGameId)", check);
    g_armed = true;
    return true;
}

bool install_after_neuter() {
    if (!detour(kServerAddress, kServerAddressHead, sizeof(kServerAddressHead),
                reinterpret_cast<void*>(&hk_server_address))) {
        static char why[200];
        std::snprintf(why, sizeof(why), "the game's login could not be blocked (0x7F67C0: %s)", last_error());
        g_why = why;
        return false;
    }
    startlog::info("[coop] FromSoftware server cut-off: the game's login is blocked in its code (0x7F67C0)");
    return true;
}

// ------------------------------------------------------------------ the game's language
// 0xC99F0 picks the language once, at the game's start (checked 2026-12-08: after our hook is in): with Steam's ISteamApps it calls slot 4,
// GetCurrentGameLanguage (0xC9A3C: call [rax+20h]), and matches the name against its table ("english", "french",
// "italian" ... at 0x12ADF60); without it, Windows' language (0xC9D25). The hook is on the two instructions after the
// call: rax = Steam's answer.
namespace {
constexpr uintptr_t kLanguageSite = 0xC9A3F;    // mov rdi,rax ; test rax,rax
constexpr wchar_t kOwnManifest[] = L"appmanifest_570940.acf";
char g_language[32] = {};
const char* g_language_from = "";

void hk_language(Regs& r) {
    const char* steam = reinterpret_cast<const char*>(r.rax);
    char said[32] = "(nothing)";
    if (steam) {
        __try {
            std::strncpy(said, steam, sizeof(said) - 1);
            said[sizeof(said) - 1] = 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            std::strcpy(said, "(unreadable)");
        }
    }
    if (g_language[0]) {
        startlog::info("[coop] The game's language: \"%s\" (%s); Steam says \"%s\" for Spacewar", g_language,
                       g_language_from, said);
        r.rax = reinterpret_cast<uintptr_t>(g_language);
    } else {
        startlog::info("[coop] The game's language: Steam's answer for Spacewar stands, \"%s\" (%s)", said,
                       g_language_from);
    }
}

// A language name as Steam writes them: letters only, lower case. False for anything else.
bool take_language(const char* from, size_t n) {
    if (!n || n >= sizeof(g_language)) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = from[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    for (size_t i = 0; i < n; ++i) g_language[i] = from[i] >= 'A' && from[i] <= 'Z' ? from[i] - 'A' + 'a' : from[i];
    g_language[n] = 0;
    return true;
}

// The "language" of the manifest's UserConfig block (what the player chose in the game's Steam properties).
bool manifest_language() {
    wchar_t path[MAX_PATH * 2] = {};
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH) return false;
    // <library>\steamapps\common\<folder>\DarkSoulsRemastered.exe -> <library>\steamapps\appmanifest_570940.acf
    for (int up = 0; up < 3; ++up) {
        wchar_t* slash = std::wcsrchr(path, L'\\');
        if (!slash) return false;
        *slash = 0;
    }
    std::wcscat(path, L"\\");
    std::wcscat(path, kOwnManifest);
    const HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    static char text[16384];
    DWORD got = 0;
    const BOOL ok = ReadFile(f, text, sizeof(text) - 1, &got, nullptr);
    CloseHandle(f);
    if (!ok) return false;
    text[got] = 0;
    const char* at = std::strstr(text, "\"UserConfig\"");
    if (!at) return false;
    const char* end = std::strchr(at, '}');
    at = std::strstr(at, "\"language\"");
    if (!at || (end && at > end)) return false;
    at = std::strchr(at + 10, '"');
    if (!at) return false;
    const char* close = std::strchr(at + 1, '"');
    return close && take_language(at + 1, static_cast<size_t>(close - at - 1));
}
}  // namespace

bool install_language(const char* override) {
    const bool named = override && override[0] && _stricmp(override, "auto") != 0;
    if (named && take_language(override, std::strlen(override))) {
        g_language_from = "the INI's GameLanguage";
    } else if (manifest_language()) {
        g_language_from = "chosen for Dark Souls Remastered in Steam";
    } else {
        g_language_from = "no appmanifest_570940.acf two folders above the game's: not in a Steam library";
    }
    static const uint8_t k[6] = {0x48, 0x8B, 0xF8, 0x48, 0x85, 0xC0};
    if (!mid_hook(kLanguageSite, k, sizeof(k), &hk_language)) {
        startlog::info("[coop] The game's language: the hook could not go in (0xC9A3F: %s); the game runs in Steam's "
                       "language for Spacewar", last_error());
        return false;
    }
    return true;
}

const char* why() { return g_why; }
const char* game_language() { return g_language; }
int lookups_blocked() { return g_lookups.load(); }
int logins_blocked() { return g_logins.load(); }

}  // namespace coop::cutoff
