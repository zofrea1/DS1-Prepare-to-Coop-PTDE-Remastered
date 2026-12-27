// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// A boss fight that ends with our death, because nobody else is near it (away.h): its characters start over, as in single player.
//
// A death in a session keeps the world: our reload takes the list of the dead and of the wounded along (deadlist.cpp). That is right
// for the world outside, and in a fight that goes on without us. In a fight that nobody else is in it was wrong: the boss kept the
// wounds from before our death (Champion Gundyr, 2026-12-27: 43 of 7558 missing before the death and after it), and of a boss with
// several bodies the ones that had fallen would have stayed dead.
//
// A fight's characters: the maps number them in blocks of fifty, the boss first (5000800 to 5000814: the two demons, their prince and
// what he calls). Whoever else is in the block costs nothing: a boss who is beaten has his flag, and the map's script puts him
// down at every load, as it does in a game alone.
//
// The same file as in the Dark Souls III edition, where it was found and played. No game code: tests/lostfight_test.cpp plays it.

#include <cstddef>
#include <cstdint>

namespace coop::lostfight {

constexpr int kBlock = 50;
inline int first_of(int boss) { return boss > 0 ? boss / kBlock * kBlock : 0; }
inline bool same(int boss, int entity) { return boss > 0 && entity > 0 && first_of(boss) == first_of(entity); }

// Takes everybody out of the list of the dead whom `lost` marks. Sets: {key, n characters, dead: a bit for each}.
template <class List>
int take_out(List* list, const List& lost) {
    int n = 0;
    for (const auto& l : lost) {
        for (auto& s : *list) {
            if (s.key != l.key || s.n != l.n || s.dead.size() != l.dead.size()) continue;
            for (size_t i = 0; i < l.dead.size(); ++i) {
                for (unsigned both = s.dead[i] & l.dead[i]; both; both &= both - 1) ++n;
                s.dead[i] = static_cast<uint8_t>(s.dead[i] & ~l.dead[i]);
            }
        }
    }
    return n;
}

}  // namespace coop::lostfight
