// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The offline test of src/shared/ruinslift.h: the lift between Quelaag's Domain and the Demon Ruins with several players. It plays
// the map's event at 60 frames a second, with players who stand, wait and step on.
#include "../src/shared/ruinslift.h"

#include <cstdio>
#include <vector>

namespace {
using namespace coop::ruinslift;
int g_failed = 0;
void check(bool ok, const char* what) {
    if (!ok) ++g_failed;
    std::printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
}
At off(const At& a, float x) { return At{a.x + x, a.y, a.z}; }

// The event in the game that moves the lift. `far_copy`: its waits for the animations pass at once.
struct Event {
    bool guard = true, far_copy = false;
    Lift lift;
    bool flag = false;  // the lift stands at the top
    bool waiting = true;
    uint64_t began = 0;
    int trips = 0;
    std::vector<uint64_t> at;

    void frame(const std::vector<At>& who, uint64_t now) {
        const int n = static_cast<int>(who.size());
        look(&lift, flag, who.data(), n, now);
        if (!waiting) {
            if (!far_copy && now - began < kTripMs) return;
            if (anyone(who.data(), n, flag ? kBottom : kTop, 0.5f)) return;  // the script's wait for all to be off
            waiting = true;
        }
        const struct {
            int area;
            bool flag;
            At where;
            float r;
        } groups[] = {{kOnAtBottom, true, kBottom, 0.5f}, {kOnAtTop, false, kTop, 0.5f},
                      {kNearBottom, false, kBottom, kNear}, {kNearTop, true, kTop, kNear}};
        for (const auto& g : groups) {
            if (g.flag != flag || !anyone(who.data(), n, g.where, g.r)) continue;
            if (guard && !answers(lift, g.area, who.data(), n, now)) continue;
            flag = !flag;
            waiting = false;
            began = now;
            ++trips;
            at.push_back(now);
            return;
        }
    }
};
constexpr uint64_t kFrame = 16;
}  // namespace

int main() {
    // One player: the script's own rule, with and without this file.
    for (const bool guard : {false, true}) {
        Event e;
        e.guard = guard;
        uint64_t t = 1000;
        for (; t < 3000; t += kFrame) e.frame({off(kBottom, 60)}, t);
        const int none = e.trips;
        for (; t < 20000; t += kFrame) e.frame({off(kBottom, 45)}, t);
        check(none == 0 && e.trips == 1 && e.flag, guard ? "alone: it comes from 50 m away, once" : "alone, the script by itself: the same");
        for (; t < 40000; t += kFrame) e.frame({e.trips == 1 ? kBottom : kTop}, t);
        check(e.trips == 2 && !e.flag, "alone: it takes its rider up, and waits until they are off");
    }
    // One player near each end.
    {
        Event e;
        e.guard = false;
        for (uint64_t t = 1000; t < 121000; t += kFrame) e.frame({off(kTop, 20), off(kBottom, 20)}, t);
        check(e.trips >= 11, "two players, 20 m from each end, the script by itself: it never rests");
    }
    {
        Event e;
        for (uint64_t t = 1000; t < 121000; t += kFrame) e.frame({off(kTop, 20), off(kBottom, 20)}, t);
        check(e.trips == 0, "the same: it stays where it is");
        for (uint64_t t = 121000; t < 151000; t += kFrame) e.frame({off(kTop, 20), off(kBottom, 6)}, t);
        check(e.trips == 1 && e.flag, "the one below walks up to the shaft: it comes, and stays for them");
    }
    // Somebody is about to step on at the top while the one below waits at the shaft.
    {
        Event e;
        uint64_t t = 1000;
        for (; t < 1100; t += kFrame) e.frame({off(kTop, 3), off(kBottom, 6)}, t);
        check(e.trips == 0, "somebody stands at the lift: the call from below waits");
        for (; t < 5000; t += kFrame) e.frame({off(kTop, 3), off(kBottom, 6)}, t);
        check(e.trips == 0, "for a few seconds");
        for (; t < 5100; t += kFrame) e.frame({off(kTop, 0.2f), off(kBottom, 6)}, t);
        check(e.trips == 1 && e.flag, "they step on: it goes down with them at once");
    }
    {
        Event e;
        uint64_t t = 1000;
        for (; t < 7000; t += kFrame) e.frame({off(kTop, 3), off(kBottom, 6)}, t);
        check(e.trips == 1 && e.at[0] >= 1000 + kBoardMs && e.at[0] < 1100 + kBoardMs, "they only stand there: it goes after five seconds");
    }
    {
        Event e;
        uint64_t t = 1000;
        for (; t < 8000; t += kFrame) e.frame({off(kTop, 20), off(kBottom, 20)}, t);
        for (; t < 8100; t += kFrame) e.frame({off(kTop, 3), off(kBottom, 6)}, t);
        check(e.trips == 0, "the five seconds begin when somebody comes to the lift, not when it came to rest");
    }
    // Both wait a few steps from their ends (4.2 m above and 5.8 m below, seen on two PCs): it comes, and there is time to get on.
    {
        Event e;
        uint64_t t = 1000;
        for (; t < 6000 + kTripMs; t += kFrame) e.frame({off(kTop, 4.2f), off(kBottom, 5.8f)}, t);
        check(e.trips == 1 && e.flag, "both wait a few steps from their ends: it comes down");
        for (; t < 10000 + kTripMs; t += kFrame) e.frame({off(kTop, 4.2f), off(kBottom, 5.8f)}, t);
        check(e.trips == 1, "and does not leave again before the one below can walk over to it");
        for (; t < 10100 + kTripMs; t += kFrame) e.frame({off(kTop, 4.2f), kBottom}, t);
        check(e.trips == 2 && !e.flag, "they step on: it goes up with them at once");
    }
    // The game that moves it is far away, and its copy does not wait for the animations.
    {
        Event e;
        e.guard = false;
        e.far_copy = true;
        uint64_t t = 1000;
        e.frame({kTop, off(kBottom, 200)}, t);
        const At ride{122.7f, -285.0f, 125.8f};
        for (t = 1016; t < 1100; t += kFrame) e.frame({ride, off(kBottom, 200)}, t);
        check(e.trips > 1, "a far game's copy, the script by itself: the rider on the way down is near the top still, and calls it back");
        Event f;
        f.far_copy = true;
        f.flag = true;
        f.trips = 1;
        f.lift.flag = 1;
        f.lift.began = 1000;
        f.lift.empty = false;
        for (t = 1016; t < 9000; t += kFrame) f.frame({ride, off(kBottom, 200)}, t);
        for (t = 9000; t < 9100; t += kFrame) f.frame({ride, off(kTop, 6)}, t);
        check(f.trips == 1, "with the trip's time counted it goes on, whoever is near the top");
        for (; t < 14000; t += kFrame) f.frame({kBottom, off(kTop, 6)}, t);
        check(f.trips == 1, "nor while the rider still stands on it below");
        for (; t < 14100; t += kFrame) f.frame({off(kBottom, 2), off(kTop, 6)}, t);
        check(f.trips == 1, "nor as they step off");
        for (; t < 20000; t += kFrame) f.frame({off(kBottom, 12), off(kTop, 6)}, t);
        check(f.trips == 2 && !f.flag, "they are off and away: it goes up to the friend");
    }
    // A load, or the first look: nothing is known of a trip, so nothing is held back.
    {
        Lift l;
        const At who[] = {off(kTop, 20), off(kBottom, 6)};
        check(answers(l, kNearBottom, who, 2, 5), "no look yet: the script's own answer");
        look(&l, true, who, 2, 1000);
        check(l.began == 0 && l.empty && answers(l, kNearTop, who, 1, 1000), "the first look begins no trip");
        check(answers(l, kOnAtBottom, who, 2, 1000), "whoever stands on it rides");
        check(answers(l, 0, who, 2, 1000) && answers(l, kNearBottom, who, 2, 1000), "other areas and the end it is at: the script's");
    }
    check(call_run(16) && !call_run(3) && !call_run(24) && !call_run(31), "only a run from the wait for a call is one");
    check(at_top(0x0E000000, off(kTop, 5)) && !at_top(0x0E000000, off(kTop, 12)) && !at_top(0x0E010000, kTop) &&
              !at_top(0xFFFFFFFF, kTop),
          "at the top in Quelaag's Domain");

    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
