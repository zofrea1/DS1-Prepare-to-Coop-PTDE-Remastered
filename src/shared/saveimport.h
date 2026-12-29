// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// A first start of the co-op: its save file is not there yet, and the player may want to go on with the characters they have, those
// of the normal game or those of Seamless Co-op (by Yui). Which saves are there, and a copy of one of them as the co-op's. The
// three lie in one folder under one name with different endings, in every game of the family: DS30000.sl2, .co2 and .ptc.
//
// A copy, never a move: the player's own save is opened for reading only, and nothing here can write to a file that ends as one
// of the two. The copy is written under a name of its own, read back and checked, and takes the co-op's name only when nothing has
// that name. Nothing of a game, so that the editions share it (tests/ds3/saveimport_test.cpp). The box that asks: importbox.h.

#include <cstdint>
#include <string>
#include <vector>

namespace saveimport {

// The game's own test of a save's bytes: whole, or why not (savecopy::whole).
using WholeFn = bool (*)(const std::vector<uint8_t>& bytes, std::string* why);

struct Place {
    std::wstring folder;  // without a slash at its end
    std::wstring name;    // DS30000
    std::wstring own;     // the co-op's ending: ptc
};

enum class Save { none, whole, unusable };  // unusable: it is there, but cannot be read or is damaged

struct Found {
    bool own = false;  // the co-op has a save here, or a copy or the game's own backup of one. In doubt true
    Save normal = Save::none;
    Save seamless = Save::none;
    std::string normal_why, seamless_why;  // of an unusable one, for the log

    // Whether there is anything to ask.
    bool ask() const { return !own && (normal == Save::whole || seamless == Save::whole); }
};

// Looks, and changes nothing. With a save of the co-op's there, the other two are not opened.
Found look(const Place& place, WholeFn whole);

enum class Kind { normal, seamless };

// The co-op's save as a copy of `kind`. False: `why` says why not (for the log), and nothing is left behind.
bool copy(const Place& place, Kind kind, WholeFn whole, std::string* why);

}  // namespace saveimport
