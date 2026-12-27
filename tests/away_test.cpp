// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The offline test of src/shared/away.h: a player fell in a boss fight; do the others still decide it?
#include "../src/shared/away.h"

#include <cstdio>
#include <limits>
#include <vector>

namespace {
using namespace coop::away;
int g_failed = 0;
void check(bool ok, const char* what) {
    if (!ok) ++g_failed;
    std::printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
}

constexpr float kFell[3] = {100, 20, -300};
Mate at(float metres) {
    Mate m;
    m.pos[0] = kFell[0] + metres;
    m.pos[1] = kFell[1];
    m.pos[2] = kFell[2];
    m.pos_age = 0.5;
    m.no_boss_awake = true;
    return m;
}
bool all_away(const std::vector<Mate>& team) {
    for (const Mate& m : team) {
        if (!is_away(m, kFell)) return false;
    }
    return !team.empty();
}
// Seconds until the wait ends when the team stays as it is, -1 not within ten minutes.
double ends_after(const std::vector<Mate>& team) {
    Wait w;
    w.begin();
    for (int i = 0; i <= 600 * 30; ++i) {
        if (w.step(all_away(team), i / 30.0)) return i / 30.0;
    }
    return -1;
}
}  // namespace

int main() {
    const double host_far = ends_after({at(632)});
    check(host_far >= 3.0 && host_far < 3.1, "the host stands at a bonfire 632 m away: over after three seconds");
    check(ends_after({at(20)}) < 0, "somebody in the arena: it waits");
    check(ends_after({at(140)}) < 0, "somebody on the way to the door: it waits");
    check(ends_after({at(632), at(20)}) < 0, "one far, one near: it waits");
    check(ends_after({at(632), at(900)}) > 0, "both far: over");
    Mate m = at(632);
    m.boss_fight = true;
    check(ends_after({m}) < 0, "far, but a boss's health bar is up in their game: it waits");
    m = at(632);
    m.no_boss_awake = false;
    check(ends_after({m}) < 0, "far, but the boss is awake in their game, or an older version does not say: it waits");
    m = at(632);
    m.cutscene = true;
    check(ends_after({m}) < 0, "far, in a cutscene: it waits");
    m = at(632);
    m.loading = true;
    check(ends_after({m}) < 0, "far, in a load: it waits");
    m = at(632);
    m.pos_age = 10;
    check(ends_after({m}) < 0, "a position ten seconds old: it waits");
    m.pos_age = -1;
    check(ends_after({m}) < 0, "no position yet: it waits");
    m = at(632);
    m.pos[1] = std::numeric_limits<float>::quiet_NaN();
    check(ends_after({m}) < 0, "a position that is no number: it waits");
    check(ends_after({}) < 0, "nobody stands: not this rule's business");

    Wait w;
    w.begin();
    bool ended = false;
    for (int i = 0; i < 300; ++i) ended = w.step(i % 60 != 59, i / 30.0) || ended;  // near for one frame every two seconds
    check(!ended, "somebody comes near again and again: the three seconds begin anew each time");
    check(!w.step(true, 100.0) && !w.step(true, 102.9) && w.step(true, 103.1), "they leave for good: over three seconds later");
    w.begin();
    check(!w.step(true, 200.0), "the next death begins anew");

    std::printf("%d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
