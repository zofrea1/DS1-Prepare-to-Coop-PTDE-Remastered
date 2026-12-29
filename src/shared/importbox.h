// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The box of a first start (saveimport.h): bring the characters of the normal game or of Seamless Co-op along, or start fresh. A
// window of our own in the game's process, before the game has one: a Windows message box has no choice that is switched off. It
// follows the mouse and touch, the keyboard (arrows, Tab, Enter, Esc) and a controller (up, down, A), as a Steam Deck or a PC at a
// television may have nothing else. Nothing of a game, so that the editions share it.

#include "saveimport.h"

#include <string>

namespace importbox {

enum class Answer {
    fresh,     // the button, Esc, or the window closed
    normal,
    seamless,
    no_box,    // Windows could not show it
};

struct Question {
    saveimport::Save normal = saveimport::Save::none;
    saveimport::Save seamless = saveimport::Save::none;
    std::wstring file;    // the co-op's save, as the box names it: DS30000.ptc
    bool failed = false;  // the last answer's copy could not be made: the box says so and asks again
};

// Shows the box in the language of lang.h and waits for the answer, on a thread of its own. Not in DllMain.
Answer ask(const Question& question);

}  // namespace importbox
