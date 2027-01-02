// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The flags of the moment at a rest (Dark Souls, both editions; each rules.cpp has its game's side).
//
// A rest puts the world back: the characters first, and some frames later the flags of the moment go and the scripts begin anew. The
// game clears those flags (PTDE 0xD38610, Remastered 0x4F20B0) in the player's own world alone, for in the game nobody rests in
// another's. A co-op guest's copy of the host's world is another store, and there they stayed on until the next load: an ambush that
// had been sprung lay in wait again in the host's game and stood awake in the guest's.
// So whoever visits has the same ones cleared in that store, right behind the game's, in the same frame. Every game does it for
// itself, and nobody is told.
//
// The games are not put back in the same moment. The one who rests is put back behind the others, whose games do it at once when they hear of the rest
// (Dark Souls III, 2027-01-01: 1.3 and 2.7 s behind). The scripts of a game that is ahead have begun anew and may
// have told us of a flag of the new world while ours has still to be put back: such a flag comes back on after the clearing (Told). So
// it is with the host, whose own store the game clears.
//
// Plain rules (tests/restflags_test.cpp).

#include <set>
#include <utility>

namespace coop::restflags {

// What the game clears: of the general flags (group 0) 5000-5999, of the maps' own (1AABSnnn, group 1) the thousands 5 and 6.
constexpr bool sub_goes(int group, int sub) { return (group == 0 && sub == 5) || (group == 1 && (sub == 5 || sub == 6)); }
constexpr bool goes(int id) {
    if (id < 0 || (id > 9999 && id < 10000000)) return false;
    return sub_goes(id / 10000000, id / 1000 % 10);
}

// A flag that another player's game told before it had heard of the last rest is of the old world: gone there by now, and here in a moment or
// already. It is not taken, or an ambush that was sprung as somebody rested would stand sprung in one game alone. Every game names a
// rest as it hears of it, and messages keep their order, so `knew` (it has named that rest) tells. Not for ever: who came after the rest names none.
constexpr double kOldWord = 3.0;
constexpr bool old_word(int id, bool knew, double since_rest) { return !knew && since_rest < kOldWord && goes(id); }

// What the others told of the new world before ours was put back.
class Told {
public:
    static constexpr double kMost = 60.0;  // a load after this is no answer to that rest
    static constexpr double kOld = 10.0;   // a reset comes within three seconds: after this, none does

    // Somebody has rested, we or a friend, and our world is still the old one: it is put back soon, or by the load that we are about to
    // make.
    void rested(double now) {
        if (!waits_ || now - since_ > kMost) on_.clear();
        waits_ = true;
        since_ = now;
    }
    void heard(int id, bool on) {
        if (!waits_ || !goes(id)) return;
        if (on) {
            on_.insert(id);
        } else {
            on_.erase(id);
        }
    }
    // What our own game sets meanwhile is of the old world, and gone here in a moment: nobody is told, for theirs may be new already.
    bool old_world(int id, double now) const { return waits_ && goes(id) && now - since_ <= kOld; }
    // A load begins. Whether it takes the place of a reset that has still to come: the flags go now.
    bool load(double now) {
        if (waits_ && now - since_ <= kMost) return true;
        drop();
        return false;
    }
    // The flags of the moment are gone here: those that come back on.
    std::set<int> cleared(double now) {
        std::set<int> on;
        if (waits_ && now - since_ <= kMost) on = std::move(on_);
        drop();
        return on;
    }
    void drop() {
        waits_ = false;
        on_.clear();
    }
    bool waits() const { return waits_; }

private:
    bool waits_ = false;
    double since_ = 0;
    std::set<int> on_;
};

}  // namespace coop::restflags
