// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// What a start of the game is, by the launcher's variable and the INI's PrepareToCoop (src/shared/startmode.h), through the real
// readers (the FPS Unlock's settings.cpp, src/dsr/config.cpp) and real files in a folder of the test's own. Exit code 0 when all
// pass.
//
//   startmode_test.exe FOLDER SHIPPED.INI
#include "config.h"
#include "extension.h"
#include "lang.h"
#include "log.h"
#include "settings.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// (settings.cpp's log and languages: not looked at here.)
void log_write(const char*, const char*, ...) {}
const char* lang_from_name(const char*) { return "en"; }
// (Its presence alone: the co-op's INI comes before the FPS Unlock's.)
const DsrExtension* dsr_extension() {
    static const DsrExtension e = {};
    return &e;
}

namespace {

using startmode::Run;

int g_failed = 0, g_done = 0;
std::wstring g_dll;   // the DLL's path: its folder holds the INI
std::wstring g_ini;

const char* name(Run r) {
    return r == Run::coop ? "co-op" : r == Run::alone ? "FPS Unlock alone" : "refused";
}

void write(const std::string& text) { std::ofstream(g_ini, std::ios::binary | std::ios::trunc) << text; }

// Both starts, without and with the variable, of the INI as it lies there. A refusal has to say why; nothing else may.
void expect(const std::string& what, Run plain, Run launched) {
    for (const bool l : {false, true}) {
        const CoopConfig c = coop_config_load(g_dll.c_str(), l);
        const Run want = l ? launched : plain;
        const bool save = want == Run::coop || (want == Run::refused && l);  // the co-op's save, and it alone
        const bool ok = c.start.run == want && c.start.own_save == save && c.enabled == (want == Run::coop || want == Run::refused) &&
                        (c.start_problem.empty() == (want != Run::refused));
        ++g_done;
        if (ok) continue;
        ++g_failed;
        std::printf("FAILED  %s, %s: %s (save %d), wanted %s; \"%s\"\n", what.c_str(), l ? "launcher" : "Steam", name(c.start.run),
                    c.start.own_save, name(want), c.start_problem.c_str());
    }
}

void line(const std::string& value, Run plain, Run launched) {
    write("[PrepareToCoop]\r\n" + value + "\r\nPassword = abc\r\n");
    expect(value, plain, launched);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string folder = argv[1];
    CreateDirectoryA(folder.c_str(), nullptr);
    g_dll = std::wstring(folder.begin(), folder.end()) + L"\\dinput8.dll";
    g_ini = std::wstring(folder.begin(), folder.end()) + L"\\DSR-Coop-FPS-Unlock.ini";

    // The file as it is shipped.
    std::ifstream shipped(argv[2], std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(shipped)), std::istreambuf_iterator<char>());
    write(text);
    if (text.find("\nPrepareToCoop = launcher\n") == std::string::npos) ++g_failed, std::printf("FAILED  the shipped INI does not say launcher\n");
    expect("the shipped INI", Run::alone, Run::coop);

    // The three words, as people write them.
    for (const char* v : {"launcher", "Launcher", "LAUNCHER", "launcher # note"}) {
        line(std::string("PrepareToCoop = ") + v, Run::alone, Run::coop);
    }
    for (const char* v : {"true", "TRUE", "1", "yes", "on"}) line(std::string("PrepareToCoop = ") + v, Run::coop, Run::coop);
    // false and the launcher at once: never co-op, and not online in its place either.
    for (const char* v : {"false", "False", "0", "no", "off"}) line(std::string("PrepareToCoop = ") + v, Run::alone, Run::refused);
    line("SeamlessCoop = false", Run::alone, Run::refused);  // the key's old name

    // No such line: as shipped.
    line("; PrepareToCoop = true", Run::alone, Run::coop);

    // Mistakes: offline, and never the co-op's save without the launcher.
    for (const char* v : {"PrepareToCoop = maybe", "PrepareToCoop =", "PrepareToCoop = lancher", "PrepareToCoop = launcher.exe",
                          "PrepareToCoop = true false", "PrepareToCoop = true\r\nPrepareToCoop = false",
                          "PrepareToCoop = launcher\r\nPrepareToCoop = true", "PrepareToCoop = launcher\r\nPrepareToCoop = false"}) {
        line(v, Run::refused, Run::refused);
    }
    line("PrepareToCoop = launcher\r\nPrepareToCoop = Launcher", Run::alone, Run::coop);
    // A line that is not the key's at all counts as none (the FPS Unlock's reader passes it over).
    for (const char* v : {"PrepareToCoop", "Prepare to Co-op = true", "PrepareToCoop launcher", "PrepareToCoop: false", "PrepareToCoopp = true"}) line(v, Run::alone, Run::coop);
    write("");
    expect("an empty file", Run::alone, Run::coop);
    DeleteFileW(g_ini.c_str());
    expect("no file", Run::refused, Run::refused);
    write("PrepareToCoop = launcher\r\n");
    const HANDLE held = CreateFileW(g_ini.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    expect("a file another program holds", Run::refused, Run::refused);
    CloseHandle(held);

    // UTF-16, as an old Notepad writes it: no key is found in it.
    std::string wide = "\xFF\xFE";
    for (const char c : std::string("PrepareToCoop = launcher\r\n")) wide += c, wide += '\0';
    write(wide);
    expect("UTF-16", Run::alone, Run::coop);

    // The variable.
    const auto asks = [](const wchar_t* v, bool want) {
        ++g_done;
        if (startmode::launched(v) != want) ++g_failed, std::printf("FAILED  PTC_COOP = \"%ls\"\n", v ? v : L"(not set)");
    };
    asks(nullptr, false);
    asks(L"", false);
    asks(L"0", false);
    asks(L"1", true);
    asks(L"true", true);
    asks(L"01", true);

    std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASSED", g_done, g_failed);
    return g_failed ? 1 : 0;
}
