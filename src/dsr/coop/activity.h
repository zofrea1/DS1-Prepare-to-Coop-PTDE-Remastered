// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// 3.3.0: who is playing, in the Co-op settings (the user, 2026-12-09: the activity page's moment-to-moment numbers
// without leaving the game). The numbers are the activity page's own (zors.dev/ptc: counts only, no names), read
// once when the game starts and once a minute while the settings are open; the whole page opens in the Steam
// overlay's browser. ShowActivity = false: nothing is asked.
namespace coop::activity {

void start(bool on);
void tick();  // the co-op tick

// The Co-op page's live lines (SettingsMenuRow::live / live_help / action).
void row_now(wchar_t* out, int size);
void help_now(wchar_t* out, int size);
void row_open(wchar_t* out, int size);
void help_open(wchar_t* out, int size);
void row_free(wchar_t* out, int size);
void help_free(wchar_t* out, int size);
void row_page(wchar_t* out, int size);
void open_page();
// The same for any page (the test command). False: not asked.
bool open_url(const char* url);

}  // namespace coop::activity
