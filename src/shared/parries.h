// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// A parry counts for whoever makes it, also when another player's game runs the enemy (3.9.0; the Elden Ring and Dark
// Souls III editions do the same). Both editions share this part, which holds no game code (tests/parries_test.cpp);
// what it is for and what the games do is told in src/coop/parries.cpp.

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace coop::parries {

// Which animation a character is in, and the second in it.
struct Motion {
    int number = -1;
    float second = 0;
};

// An animation's number without the set it was taken from (a01_3000 is 13000).
constexpr int plain(int number) { return number < 0 ? -1 : number % 10000; }
// The stagger of a parry: 2100 for every enemy (chr/enemyCommon.esd, the same in both games: damage type 5 leads to
// state 55, which plays it; its first 1.83 s take a riposte).
constexpr bool stagger(int number) { return plain(number) == 2100; }
// Something else has struck it: the other damage animations, but not a blow on its guard (22xx), and a throw (90xx;
// 2500 a backstab, 2510 to 2512 the riposte, 2520 to 2522).
constexpr bool struck(int number) {
    const int p = plain(number);
    return (p >= 2000 && p < 3000 && !(p >= 2200 && p < 2300) && !stagger(number)) || (p >= 9000 && p < 9060);
}
// An animation that may hold a blow to parry (the 35 enemies' TAE event 0, type 5: 3000 to 4105, a few at 500 and
// 9061); the people's left hand and running blows are 5000 to 5130.
constexpr bool blow(int number) {
    const int p = plain(number);
    return (p >= 3000 && p < 5200) || (p >= 500 && p < 600) || (p >= 9060 && p < 9100);
}
// The same motion goes on; else it is another, or the same begun anew.
constexpr bool goes_on(const Motion& before, const Motion& now) {
    return before.number == now.number && now.second >= before.second - 0.02f;
}

// ---------------------------------------------------------------- the last swings of the enemies here
class Swings {
public:
    static constexpr size_t kKept = 4;     // of each enemy
    static constexpr double kGone = 2.0;   // not looked at for so long: forgotten
    static constexpr double kReach = 0.6;  // seconds: a parry's word comes no later than so
    static constexpr float kOff = 0.1f;    // seconds in the motion: the frames of two games, and what a motion runs
                                         // faster to catch up

    enum class Say : uint8_t {
        Parried,  // carry it out
        Wait,     // the swing has not come so far here
        Already,  // this swing is parried
        Shut,     // that motion could not be parried there
        Struck,   // something else has struck the enemy since
        Late,
        Unknown,  // no such motion
    };

    // One enemy, once a frame. `open`: its blow can be parried now.
    void see(uint16_t enemy, const Motion& m, bool open, double now) {
        One& e = all_[enemy];
        e.seen = now;
        if (m.number < 0) return;
        if (!e.count || !goes_on(e.last().at, m)) {
            // (In a chained blow's first frame the number is new and the second still the old blow's: that was no
            // swing, and the next frame puts it right.)
            const bool stale = e.count && e.last().frames == 1 && e.last().at.number == m.number;
            if (!stale) {
                e.last_ = (e.last_ + 1) % kKept;
                e.count += e.count < kKept;
            }
            e.last() = Swing{};
            e.last().begun = now - m.second;
        }
        Swing& s = e.last();
        s.at = m;
        ++s.frames;
        if (open) {
            if (!s.open && s.windows < s.window.size()) s.window[s.windows++] = {m.second, m.second};
            s.window[s.windows - 1].to = m.second;
        }
        s.open = open;
    }
    void looked(double now) {
        for (auto it = all_.begin(); it != all_.end();)
            it = now - it->second.seen > kGone ? all_.erase(it) : std::next(it);
    }
    // A parry of the swing that stood at `m` on the parrier's screen.
    Say ask(uint16_t enemy, const Motion& m, double now) const {
        const Swing* swing = nullptr;
        return find(enemy, m, now, &swing);
    }
    // ... is carried out.
    void done(uint16_t enemy, const Motion& m, double now) {
        const Swing* swing = nullptr;
        find(enemy, m, now, &swing);
        if (swing) const_cast<Swing*>(swing)->parried = true;
    }
    void clear() { all_.clear(); }

private:
    struct Window {
        float from = 0, to = 0;
    };
    struct Swing {
        Motion at;         // as last seen
        unsigned frames = 0;
        double begun = 0;  // when its second 0 was
        bool parried = false, open = false;
        std::array<Window, 6> window{};
        size_t windows = 0;
    };
    struct One {
        std::array<Swing, kKept> swing;
        size_t last_ = 0, count = 0;
        double seen = 0;
        Swing& last() { return swing[last_]; }
    };
    Say find(uint16_t enemy, const Motion& m, double now, const Swing** found) const {
        // The stagger can be "parried" in its first frame (the swing's flag still stands): two parries of one blow, in two games. The
        // enemy staggered anew a tenth of a second later (two PCs, 2026-12-25).
        if (stagger(m.number)) return Say::Already;
        const auto it = all_.find(enemy);
        if (it == all_.end()) return Say::Unknown;
        const One& e = it->second;
        Say best = Say::Unknown;  // (of the swings that are not it)
        bool hit = false, staggered = false;
        for (size_t i = 0; i < e.count; ++i) {  // the newest first
            const Swing& s = e.swing[(e.last_ + kKept - i) % kKept];
            if (s.at.number != m.number) {
                staggered = staggered || stagger(s.at.number);
                hit = hit || struck(s.at.number);
                continue;
            }
            if (!i && s.frames == 1 && s.at.second > kOff) {  // its second may be the old blow's: ask again
                best = Say::Wait;
                continue;
            }
            if (s.at.second < m.second - kOff) {  // it has not come so far: it has just begun, or was cut short
                if (!i) best = Say::Wait;
                continue;
            }
            if (now - (s.begun + m.second) > kReach) return best == Say::Unknown ? Say::Late : best;
            *found = &s;
            if (s.parried || staggered) return Say::Already;
            if (hit) return Say::Struck;
            for (size_t w = 0; w < s.windows; ++w) {
                if (m.second >= s.window[w].from - kOff && m.second <= s.window[w].to + kOff) return Say::Parried;
            }
            return !i && s.at.second < m.second + kOff ? Say::Wait : Say::Shut;
        }
        return best;
    }
    std::unordered_map<uint16_t, One> all_;
};

inline const char* text(Swings::Say say) {
    static const char* const k[] = {"carried out",
                                    "the blow has not come so far here",
                                    "that swing is parried already",
                                    "the blow could not be parried there",
                                    "something else has struck it since",
                                    "too late",
                                    "no such blow here"};
    return k[static_cast<size_t>(say)];
}

// ---------------------------------------------------------------- the words of others that wait for their answer
class Asked {
public:
    static constexpr double kPatience = 0.3;  // for a swing that has not come so far, or an enemy just changing hands

    struct Parry {
        uint64_t from = 0;  // 0: our own player
        uint16_t enemy = 0xFFFF;
        Motion motion;
        double came = 0;
    };
    struct Answer {
        Parry parry;
        Swings::Say say;
    };
    void add(const Parry& p) {
        if (waiting_.size() < 32) waiting_.push_back(p);
    }
    // Once a frame, after the enemies were looked at. `runs(enemy)`: this game runs it. What is said is settled; a
    // parry of an enemy that we do not run is another game's to settle, and just goes.
    template <class Runs>
    std::vector<Answer> settle(Swings* swings, Runs&& runs, double now) {
        std::vector<Answer> all;
        for (auto it = waiting_.begin(); it != waiting_.end();) {
            const bool ours = runs(it->enemy), over = now - it->came > kPatience;
            const Swings::Say say = ours ? swings->ask(it->enemy, it->motion, now) : Swings::Say::Wait;
            if (!over && (say == Swings::Say::Wait || say == Swings::Say::Unknown)) {
                ++it;
                continue;
            }
            if (say == Swings::Say::Parried) swings->done(it->enemy, it->motion, now);
            if (ours) all.push_back({*it, say});
            it = waiting_.erase(it);
        }
        return all;
    }
    bool empty() const { return waiting_.empty(); }
    void clear() { waiting_.clear(); }

private:
    std::vector<Parry> waiting_;
};

// ---------------------------------------------------------------- the blows our own player has parried
// The enemy's copy here swings on until its own game's word is back: that blow is over for whoever parried it.
class Warded {
public:
    static constexpr double kHeld = 1.0;  // seconds: far more than the way there and back

    void add(uint16_t enemy, const Motion& m, double now) {
        last_ = {enemy, m, now};
        on_ = true;
    }
    // One enemy, once a frame: when the blow is over, the next is another, also the same one begun anew.
    void see(uint16_t enemy, const Motion& m) {
        if (!on_ || enemy != last_.enemy) return;
        if (goes_on(last_.motion, m)) {
            last_.motion = m;
        } else {
            on_ = false;
        }
    }
    // Its blow that meets us at `m`: the one we have parried.
    bool holds(uint16_t enemy, const Motion& m, double now) const {
        return on_ && enemy == last_.enemy && now - last_.at <= kHeld && goes_on(last_.motion, m);
    }
    void clear() { on_ = false; }

private:
    struct {
        uint16_t enemy = 0xFFFF;
        Motion motion;
        double at = 0;
    } last_;
    bool on_ = false;
};

}  // namespace coop::parries
