// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.

// Offline test of the flags of the moment at a rest (src/shared/restflags.h), against two small games: the host's and a guest's,
// each with its store of flags, its reset some frames after the rest, and a script that sets a flag for everybody as it begins anew.
// No game is touched.
#include "../src/shared/restflags.h"

#include <cstdio>

namespace {
namespace rf = coop::restflags;

int g_failed = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) ++g_failed;
}

constexpr int kSprung = 11015300;   // an ambush that has been sprung (each game's own run)
constexpr int kBegun = 11015310;    // set for everybody by the host's script as it begins anew
constexpr int kBoss = 11010800;     // a boss's defeat: lasts
constexpr int kVisit = 11016120;    // what goes by this visit, in the 6000s

struct Guest {
    bool mended = true;
    std::set<int> store{kSprung, kVisit, kBoss};
    rf::Told told;
    void hear(int id, bool on) {
        if (on) store.insert(id); else store.erase(id);
        told.heard(id, on);
    }
    void clear(double now = 12) {
        if (!mended) return;
        for (auto it = store.begin(); it != store.end();) it = rf::goes(*it) ? store.erase(it) : std::next(it);
        for (int id : told.cleared(now)) store.insert(id);
    }
};
}  // namespace

int main() {
    check(rf::goes(5000) && rf::goes(5999) && !rf::goes(4999) && !rf::goes(6000), "general flags: 5000 to 5999 alone");
    check(rf::goes(11015000) && rf::goes(11015999) && rf::goes(11016999), "a map's flags: the thousands 5 and 6");
    check(!rf::goes(11014999) && !rf::goes(11017000) && !rf::goes(11010800) && !rf::goes(11010005), "... and no others: what lasts stays");
    check(!rf::goes(21015400) && !rf::goes(51015000) && !rf::goes(61015000) && !rf::goes(71015000) && !rf::goes(-1) && !rf::goes(0) &&
          !rf::goes(105000), "item lots, talks and everything else: none");
    {
        Guest g;
        g.mended = false;
        g.told.rested(10);
        g.clear();
        check(g.store.count(kSprung) && g.store.count(kVisit), "as it was: the sprung ambush stays sprung in the guest's copy");
    }
    {
        Guest g;
        g.told.rested(10);
        g.clear();
        check(!g.store.count(kSprung) && !g.store.count(kVisit) && g.store.count(kBoss), "a friend's rest: they go, the boss stays beaten");
        check(!g.told.waits(), "... and nothing waits any longer");
    }
    {
        Guest g;
        g.told.rested(10);
        g.hear(kBegun, true);
        g.hear(kBoss + 1, true);
        g.clear();
        check(g.store.count(kBegun) && !g.store.count(kSprung), "told of the new world before our reset: on again behind it");
        check(g.store.count(kBoss + 1) != 0, "... and what lasts was never touched");
    }
    {
        Guest g;
        g.told.rested(10);
        g.hear(kBegun, true);
        g.hear(kBegun, false);
        g.clear();
        check(!g.store.count(kBegun), "on and off again before our reset: off");
    }
    {
        Guest g;
        g.hear(kBegun, true);
        g.told.rested(10);
        g.clear();
        check(!g.store.count(kBegun), "told before the rest: of the old world, it goes");
    }
    {
        Guest g;
        g.hear(kBegun, true);
        g.told.rested(10);  // our own, and the host's world is put back before ours
        g.hear(kBegun + 1, true);
        g.clear();
        check(!g.store.count(kBegun) && g.store.count(kBegun + 1), "our own rest: what is told from then on is of the new world");
    }
    {
        Guest g;
        g.told.rested(10);  // ... which a load at home put off
        g.hear(kBegun, true);
        g.told.rested(200);
        g.clear(201);
        check(!g.store.count(kBegun), "told after a rest long ago: of an old world by now");
        g.told.rested(300);
        g.hear(kBegun, true);
        g.clear(400);
        check(!g.store.count(kBegun), "... and a clearing long after a rest is not that rest's");
    }
    {
        Guest g;
        g.told.rested(10);
        g.hear(kBegun, true);
        g.told.rested(11);
        g.clear();
        check(g.store.count(kBegun) != 0, "two friends rest at once: what the first told is not forgotten");
    }
    {
        Guest g;
        g.told.rested(10);
        g.hear(kBegun, true);
        check(g.told.load(18), "a friend rests while we lie dead: our load puts the flags off");
        g.clear(18);
        check(g.store.count(kBegun) && !g.store.count(kSprung), "... and keeps what was told since");
        check(!g.told.load(19), "... once");
    }
    {
        Guest g;
        check(!g.told.load(5), "a load without a rest before it: not ours to clear");
        g.told.rested(10);
        check(!g.told.load(100), "a load long after a rest: neither");
    }
    {
        rf::Told told;
        check(!told.old_world(kSprung, 5), "no rest: what we do is told");
        told.rested(10);
        check(told.old_world(kSprung, 11) && !told.old_world(kBoss, 11), "sprung between a rest and our reset: of the old world, and a boss is not");
        check(!told.old_world(kSprung, 21), "... and not for ever, should no reset come");
        told.cleared(12);
        check(!told.old_world(kSprung, 12), "... and after the reset it is news again");
    }
    check(rf::old_word(kSprung, false, 0.1), "told by who had not heard of the rest: of the old world, not taken");
    check(!rf::old_word(kSprung, true, 0.1), "... by who had: of the new one");
    check(!rf::old_word(kBoss, false, 0.1), "... and what lasts is taken from everybody");
    check(!rf::old_word(kSprung, false, 3.5), "... and not for ever: who came after the rest names none");
    std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
