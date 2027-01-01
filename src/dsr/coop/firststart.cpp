// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "firststart.h"

#include "cutoff.h"
#include "fpsu_buildcfg.h"
#include "hook.h"
#include "lang.h"
#include "settings.h"
#include "startlog.h"
#include "steam.h"
#include "../../shared/importbox.h"
#include "../../shared/saveimport.h"
#include "../../shared/savewhole.h"
#include "../../shared/savewrite.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <cstring>
#include <string>

extern const LangBlob kCoopLang[];  // coop_lang_data.cpp

namespace coop::firststart {
namespace {

using importbox::Answer;
using saveimport::Save;

std::atomic<bool> g_asking{false};

const char* word(Save s) { return s == Save::whole ? "there" : s == Save::none ? "none" : "not usable"; }

// Documents\NBGI\DARK SOULS REMASTERED\<the account's number>, as the game puts it together (0xC4B30: "%s/NBGI/DARK SOULS
// REMASTERED/%d/", for a game in Japanese "FromSoftware" in the place of "NBGI"). Which of the two it asks 0xC8400, which asks
// Steam for the language the first time (0xC99F0, through cutoff.cpp's answer) and keeps it; both run here a moment before the
// game's own first call. False: Steam or Windows gave no answer, or this is not the code we know.
constexpr uintptr_t kRegion = 0xC8400;
const uint8_t kRegionHead[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0xBB, 0x02, 0x00, 0x00, 0x00, 0xE8};  // push rbx ; sub rsp,20h ; mov ebx,2 ; call

bool save_folder(std::wstring* folder) {
    const uint64_t id = steam::account();
    wchar_t documents[MAX_PATH] = L"", number[16];
    if (!id || !coop::bytes_match(kRegion, kRegionHead, sizeof(kRegionHead)) ||
        FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents))) {
        return false;
    }
    const bool japan = reinterpret_cast<int (*)()>(coop::image() + kRegion)() == 0;
    swprintf_s(number, L"%d", static_cast<int>(static_cast<uint32_t>(id)));
    *folder = std::wstring(documents) + (japan ? L"\\FromSoftware" : L"\\NBGI") + L"\\DARK SOULS REMASTERED\\" + number;
    return true;
}

struct Ini {
    std::string language;
    bool remote_control = false;
};

// The box's language: the INI's Language, else the game's. (gamelang.cpp sets the same two, from the start-up thread and once the
// game has chosen: the box does not wait for it.)
void choose_language(const std::wstring& dll_path, const std::string& asked) {
    lang_register(kCoopLang);
    const std::wstring dir = dll_path.substr(0, dll_path.find_last_of(L'\\') + 1);
    if (const char* code = lang_from_name(asked.c_str())) lang_set_page(code, dir.c_str());
    const char* game = lang_from_name(cutoff::game_language());
    lang_set(game ? game : "en", dir.c_str());
}

void ask_now(const char* save_extension, const char* test_answer) {
    HMODULE self = nullptr;
    wchar_t dll_path[MAX_PATH] = L"";
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const wchar_t*>(&ask_now), &self);
    GetModuleFileNameW(self, dll_path, MAX_PATH);
    Ini ini;
    settings_read_keys(dll_path, [&ini](const std::string& key, const std::string& value) {
        if (key == "language") ini.language = value;
        if (key == "remotecontrol") ini.remote_control = settings_parse_bool(value);
    });
    saveimport::Place place;
    if (!save_folder(&place.folder)) {
        startlog::error("[coop] First start: the save's folder is not known (Steam or Windows gave no answer): nothing is asked");
        return;
    }
    const bool scripted = FPSU_DIAGNOSTICS && (*test_answer || ini.remote_control) && std::strcmp(test_answer, "box") != 0;
    const savewrite::Verdict may = savewrite::test(place.folder);
    if (may.ok) {
        startlog::info("[coop] Saves: %s", savewrite::why(may).c_str());
    } else {
        startlog::error("[coop] Saves: THE GAME CANNOT SAVE: %s%s", may.folder == place.folder ? "" : "(the save's own folder is not there yet) ",
                        savewrite::why(may).c_str());
        if (!scripted) {
            choose_language(dll_path, ini.language);
            const LangPage own_text;  // (a Windows font: the INI's Language)
            MessageBoxW(nullptr, savewrite::message(may, L"DarkSoulsRemastered.exe").c_str(), L"Prepare to Co-op",
                        MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
        }
        return;  // (no copy could be written either: the next start asks)
    }
    place.name = L"DRAKS0005";
    place.own.assign(save_extension, save_extension + std::strlen(save_extension));
    const std::string file = std::string("DRAKS0005.") + save_extension;
    const saveimport::Found found = saveimport::look(place, &savewhole::whole);
    if (found.own) return;  // every start but the first
    startlog::info("[coop] First start: there is no %s yet. The normal save: %s%s%s; Seamless Co-op's: %s%s%s", file.c_str(),
                   word(found.normal), found.normal_why.empty() ? "" : ", ", found.normal_why.c_str(), word(found.seamless),
                   found.seamless_why.empty() ? "" : ", ", found.seamless_why.c_str());
    if (!found.ask()) return;
    importbox::Question q;
    q.normal = found.normal;
    q.seamless = found.seamless;
    q.file.assign(file.begin(), file.end());
    if (!scripted) choose_language(dll_path, ini.language);
    for (;;) {
        Answer a;
        if (scripted) {
            a = std::strcmp(test_answer, "normal") == 0 ? Answer::normal : std::strcmp(test_answer, "seamless") == 0 ? Answer::seamless : Answer::fresh;
            startlog::info("[coop] First start: no box in this test run (RemoteControl; TestImport = box shows it)");
        } else {
            startlog::info("[coop] First start: the box asks whether to bring characters along");
            const LangPage own_text;  // (a Windows font: the INI's Language)
            a = importbox::ask(q);
        }
        if (a == Answer::no_box) startlog::error("[coop] First start: the box could not be shown (error %lu)", GetLastError());
        if (a != Answer::normal && a != Answer::seamless) {
            startlog::info("[coop] First start: a fresh start, nothing is copied");
            return;
        }
        std::string why;
        const bool normal = a == Answer::normal;
        if (saveimport::copy(place, normal ? saveimport::Kind::normal : saveimport::Kind::seamless, &savewhole::whole, &why)) {
            startlog::info("[coop] First start: %s is a copy of %s, checked", file.c_str(), normal ? "the normal save" : "Seamless Co-op's save");
            return;
        }
        startlog::error("[coop] First start: %s was NOT made: %s. The save that was to be copied is as it was", file.c_str(), why.c_str());
        if (scripted) return;
        q.failed = true;
    }
}

}  // namespace

void ask(const char* save_extension, const char* test_answer) {
    g_asking = true;
    try {
        ask_now(save_extension, test_answer);
    } catch (...) {  // (no memory for a copy of the file) never into the game
        startlog::error("[coop] First start: not enough memory: nothing is copied");
    }
    g_asking = false;
}

bool asking() { return g_asking.load(); }

}  // namespace coop::firststart
