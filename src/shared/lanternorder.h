// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// In which order the Pilgrim's Lantern tries the worlds that its search has found. The same in every edition, without the game and
// without Steam. The user, 2027-01-01: players stood alone in open worlds side by side, so the fullest world that has room and
// whose players are near our level comes first; and who has just left an open world is looking for another one, so that world comes
// last, and is taken again only when no other one takes us. Of several such worlds the one left longest ago comes first: using
// the Lantern again and again leads through all of them.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace coop::lanternorder {

constexpr double kLeftFor = 600;  // seconds

struct World {
    uint64_t lobby = 0;
    uint64_t name = 0;          // what it is known by when it was left: its host, or its lobby
    int players = 0, room = 0;  // in it, and how many it holds; not known: 0
    std::vector<int> levels;    // its co-op players'
    bool other = false;         // of another version
};

// The open worlds that we have left by our own choice.
class Left {
public:
    void note(uint64_t world, double now) {
        if (!world) return;
        forget(world);
        if (worlds_.size() >= 32) worlds_.erase(worlds_.begin());
        worlds_.push_back({world, now});
    }
    void forget(uint64_t world) {
        worlds_.erase(std::remove_if(worlds_.begin(), worlds_.end(), [world](const One& w) { return w.world == world; }), worlds_.end());
    }
    // When we left it, if that is not long ago; below 0: no.
    double at(uint64_t world, double now) const {
        for (const One& w : worlds_) {
            if (w.world == world && now - w.at < kLeftFor) return w.at;
        }
        return -1;
    }

private:
    struct One {
        uint64_t world;
        double at;
    };
    std::vector<One> worlds_;
};

// How far our level is from a world's (the mean of its co-op players'). Within 20 levels and a tenth it is the same: 0.
inline int level_gap(int own, const std::vector<int>& levels) {
    if (own <= 0 || levels.empty()) return 0;
    long sum = 0;
    for (const int v : levels) sum += v;
    const int mean = static_cast<int>(sum / static_cast<long>(levels.size()));
    return std::max(0, std::abs(own - mean) - 20 - std::max(own, mean) / 10);
}

enum class Place { Near, Far, Left, Full, Other };
inline Place place(const World& w, int own_level, double left_at) {
    if (w.other) return Place::Other;
    if (w.room > 0 && w.players >= w.room) return Place::Full;  // (what its lobby said a moment ago)
    if (left_at >= 0) return Place::Left;
    return level_gap(own_level, w.levels) ? Place::Far : Place::Near;
}

// Ties stay in Steam's order, which has the nearest ones first.
inline std::vector<World> in_order(std::vector<World> found, int own_level, const Left& left, double now) {
    const auto before = [&](const World& a, const World& b) {
        const double left_a = left.at(a.name, now), left_b = left.at(b.name, now);
        const Place in_a = place(a, own_level, left_a), in_b = place(b, own_level, left_b);
        if (in_a != in_b) return in_a < in_b;
        switch (in_a) {
            case Place::Left: return left_a < left_b;
            case Place::Far: {
                const int gap_a = level_gap(own_level, a.levels), gap_b = level_gap(own_level, b.levels);
                return gap_a != gap_b ? gap_a < gap_b : a.players > b.players;
            }
            default: return a.players > b.players;
        }
    };
    std::stable_sort(found.begin(), found.end(), before);
    return found;
}

// Whether every world with room is one that we have left, and there are several of them: the player goes round them.
inline bool goes_round(const std::vector<World>& worlds, int own_level, const Left& left, double now) {
    int ours = 0;
    for (const World& w : worlds) {
        const Place in = place(w, own_level, left.at(w.name, now));
        if (in == Place::Near || in == Place::Far) return false;
        ours += in == Place::Left;
    }
    return ours > 1;
}

// For the log.
inline std::string summary(const std::vector<World>& worlds, int own_level, const Left& left, double now) {
    int n[5] = {};
    for (const World& w : worlds) ++n[static_cast<int>(place(w, own_level, left.at(w.name, now)))];
    return std::to_string(n[0]) + " with room and near our level, " + std::to_string(n[1]) + " with room and far from it, " + std::to_string(n[2]) +
           " that we left a moment ago, " + std::to_string(n[3]) + " full, " + std::to_string(n[4]) + " of another version";
}

}  // namespace coop::lanternorder
