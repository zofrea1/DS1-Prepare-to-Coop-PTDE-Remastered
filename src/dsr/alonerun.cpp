// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "alonerun.h"

#include "coop/game.h"
#include "coop/overlay.h"
#include "lang.h"
#include "version.h"

extern const LangBlob kCoopLang[];  // coop_lang_data.cpp

namespace {

bool on_wine() {
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    return wine;
}

// The line stands from the first frame until a character is loaded, and not again in this run. Nothing of the game is
// changed for it: it is drawn over the finished frame, and the character is looked for in the game's memory.
void present(IDXGISwapChain* swap_chain) {
    static bool over = false;
    if (over) return;
    over = coop::game::in_game();
    if (over) return;
    {
        const LangPage own_text;  // (drawn with a Windows font: overlay.cpp)
        coop::overlay::set_lines({on_wine() ? tr(L"Prepare to Co-op: to play co-op, set the launch option from its README")
                                            : tr(L"Prepare to Co-op: to play co-op, start PrepareToCoop-DSR.exe in the game's folder")});
    }
    coop::overlay::present(swap_chain);
}

void start(HMODULE) { lang_register(kCoopLang); }

DsrExtension make() {
    DsrExtension e = {};
    e.name = "Prepare to Co-op Edition v" PREPARE_TO_COOP_VERSION " (Remastered), started without the co-op: the FPS Unlock alone";
    e.start = &start;
    e.present = &present;
    e.stands_aside = true;
    return e;
}

const DsrExtension kAlone = make();

}  // namespace

const DsrExtension* alone_run() { return &kAlone; }
