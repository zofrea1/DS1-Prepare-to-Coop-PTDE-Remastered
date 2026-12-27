// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// Both editions: a co-op player fell in a boss fight. Is there still somebody who could decide it? (The same rule and numbers
// as Dark Souls III's, played there on two PCs on 2026-12-27.)
//
// A death in a boss fight waits while another co-op player stands (spectate.cpp). Far apart that went wrong: in Dark Souls III
// a guest began a boss alone, with the host 632 m away at a bonfire, fell, and lay there for more than three minutes, until
// the host happened to rest. Nobody was in that fight, and nobody was on the way to it.
//
// So the wait also ends when every teammate who stands is known to be far from where we fell and in no boss fight. Whoever is
// near (they may be about to come in), in any boss fight, in a cutscene or a load, or not heard of lately, keeps it as before.
// So does one whose own game has a boss awake: in a part of the world that is loaded there too, the fight goes on in that game
// without anybody, and only a rest puts it back (world.cpp, reset_after_rest). Older versions do not tell, and keep it too.
//
// No game code: tests/away_test.cpp plays it.

#include <cmath>

namespace coop::away {

constexpr float kFar = 150.0f;     // metres from where we fell: more than any boss's arena with the way to its door
constexpr double kFresh = 3.0;     // a position older than this is not known (they come every second)
constexpr double kFor = 3.0;       // it has to stay so this long

// One teammate who stands.
struct Mate {
    bool boss_fight = false, cutscene = false, loading = false;
    bool no_boss_awake = false;  // their game has said so
    float pos[3] = {};
    double pos_age = -1;  // seconds since the position came, < 0 never
};

inline bool is_away(const Mate& m, const float (&fell)[3]) {
    if (!m.no_boss_awake || m.boss_fight || m.cutscene || m.loading || m.pos_age < 0 || m.pos_age > kFresh) return false;
    float d2 = 0;
    for (int i = 0; i < 3; ++i) d2 += (m.pos[i] - fell[i]) * (m.pos[i] - fell[i]);
    return std::isfinite(d2) && d2 > kFar * kFar;
}

// Fed in every frame of the wait: true once nobody has been near the fight for kFor.
class Wait {
public:
    void begin() { since_ = -1; }
    bool step(bool all_away, double now) {
        if (!all_away) {
            since_ = -1;
            return false;
        }
        if (since_ < 0) since_ = now;
        return now - since_ >= kFor;
    }

private:
    double since_ = -1;
};

}  // namespace coop::away
