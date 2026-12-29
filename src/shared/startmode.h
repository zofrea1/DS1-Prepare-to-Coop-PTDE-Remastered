// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// What a run of the game is, for the editions that load as the game's dinput8.dll: with the co-op, or the FPS Unlock alone. It
// follows from two things, both known in DllMain before anything else is done: whether the mod's launcher started the game (it
// sets the environment variable below; on Linux the player's launch option does) and what the INI's PrepareToCoop says. Nothing
// of a game and nothing of Windows, so that every edition shares it and a test runs it (tests/ds3/startmode_test.cpp).
namespace startmode {

constexpr const wchar_t* kVariable = L"PTC_COOP";
constexpr const char* kLauncherWord = "launcher";  // PrepareToCoop = launcher

enum class Word {
    launcher,  // the co-op only when the launcher started the game. Also an INI without the key
    on,        // true: the co-op at every start
    off,       // false: never
    unclear,   // a mistake in the line, two lines that differ, or no INI that can be read
};

enum class Run {
    coop,     // the co-op behind all its guards
    alone,    // the FPS Unlock alone: the game's own save file and nothing of the co-op
    nothing,  // the DLL passes its calls on and changes nothing
    refused,  // the co-op is asked for, or nobody can say: the game is cut off from its servers, and a box says why
};

struct Choice {
    Run run;
    // The co-op's save file is the only one this run may open. False: it never opens the co-op's.
    bool own_save;
};

// The variable's value (nullptr: not set). Anything but nothing and 0 asks for the co-op: somebody set it for that.
constexpr bool launched(const wchar_t* value) { return value && value[0] && !(value[0] == L'0' && !value[1]); }

constexpr Choice choose(bool launched, Word word) {
    switch (word) {
        case Word::on: return {Run::coop, true};
        case Word::launcher: return launched ? Choice{Run::coop, true} : Choice{Run::alone, false};
        // The launcher asks for the co-op and the INI forbids it: the game must not go online in its place.
        case Word::off: return launched ? Choice{Run::refused, true} : Choice{Run::nothing, false};
        case Word::unclear: break;
    }
    return {Run::refused, launched};
}

}  // namespace startmode
