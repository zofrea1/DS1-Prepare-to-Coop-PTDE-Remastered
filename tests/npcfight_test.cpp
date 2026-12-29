// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
// The invasion of Lautrec's world with several players (src/shared/npcfight.h): games that hear each other late, one of
// them the host, and players who come along, stay away, fall, load, leave or crash. Whatever happens, no game may keep
// the fight, and the next try starts clean.
#include "../src/shared/foes.h"
#include "../src/shared/npcfight.h"

#include <cstdint>
#include <cstdio>
#include <deque>
#include <random>
#include <vector>

namespace {

using namespace coop::npcfight;

int g_failed = 0;
#define CHECK(x) ((x) ? void() : fail(#x, __LINE__))
void fail(const char* what, int line) {
    if (++g_failed <= 40) std::printf("line %d: %s\n", line, what);
}

constexpr double kFrame = 1.0 / 30;

struct Msg {
    double at;
    int to, from;
    enum { On, Tell, Over } what;
    uint16_t id;
    uint8_t bits;
};

struct Game {
    Part part;
    Sight sees;
    bool here = true;     // false: gone from the session
    double said = -10;
    uint8_t last = 0;
    int moved = 0;
    std::vector<End> ends;
};

struct Session {
    std::vector<Game> games;
    std::deque<Msg> wire;
    Table table;          // the host's, game 0
    uint16_t id = 100;
    double now = 0, began = 0, on_said = 0, delay;
    int his_health = 1000;

    explicit Session(int n, double late = 0.1) : games(static_cast<size_t>(n)), delay(late) {
        for (Game& g : games) {
            g.sees.in_map = g.sees.standing = g.sees.at_rest = true;
            g.sees.health = his_health;
        }
    }
    void send(int from, int to, decltype(Msg::what) what, uint8_t bits) { wire.push_back({now + delay, to, from, what, id, bits}); }
    void begin() {
        ++id;
        began = on_said = now;
        table.begin(now);
        games[0].part.heard(id, true, now);
        for (int i = 1; i < static_cast<int>(games.size()); ++i) send(0, i, Msg::On, 1);
    }
    void frame() {
        now += kFrame;
        while (!wire.empty() && wire.front().at <= now) {
            const Msg m = wire.front();
            wire.pop_front();
            Game& g = games[static_cast<size_t>(m.to)];
            if (!g.here) continue;
            if (m.what == Msg::On) g.part.heard(m.id, m.bits != 0, now);
            if (m.what == Msg::Over) g.part.ended(m.id, static_cast<End>(m.bits), now);
            if (m.what == Msg::Tell && m.id == id) table.told(static_cast<uint64_t>(m.from), m.bits, now);
        }
        for (int i = 0; i < static_cast<int>(games.size()); ++i) {
            Game& g = games[static_cast<size_t>(i)];
            if (!g.here) continue;
            if (!g.sees.loading && g.sees.health >= 0) g.sees.health = his_health;
            if (g.part.step(g.sees, now)) {
                ++g.moved;
                g.sees.in_hall = true;
            }
            if (const End e = g.part.take_end(); e != End::None) g.ends.push_back(e);
            const uint8_t t = g.part.tells();
            if (g.part.on() && (t != g.last || now - g.said >= 1.0)) {
                g.last = t;
                g.said = now;
                if (i == 0) table.told(0, t, now);
                else if (games[0].here) send(i, 0, Msg::Tell, t);
            }
        }
        if (!games[0].here || !table.on()) return;
        const End e = table.step(now);
        if (e != End::None) {
            games[0].part.ended(id, e, now);
            for (int i = 1; i < static_cast<int>(games.size()); ++i) send(0, i, Msg::Over, static_cast<uint8_t>(e));
        } else if (now - on_said >= 1.0) {
            on_said = now;
            games[0].part.heard(id, false, now);  // its own part hears it too
            for (int i = 1; i < static_cast<int>(games.size()); ++i) send(0, i, Msg::On, now - began < 1.5);
        }
    }
    void run(double s) {
        for (const double end = now + s; now < end;) frame();
    }
    void fall(int i) { games[static_cast<size_t>(i)].sees.standing = games[static_cast<size_t>(i)].sees.at_rest = false; }
    void load(int i, double s, bool back_in_map = true) {
        Game& g = games[static_cast<size_t>(i)];
        g.sees = Sight{};
        g.sees.loading = true;
        run(s);
        g.sees.loading = false;
        g.sees.standing = g.sees.at_rest = true;
        g.sees.in_map = back_in_map;
        g.sees.health = back_in_map ? his_health : -1;
    }
    void gone(int i) {
        games[static_cast<size_t>(i)].here = false;
        games[static_cast<size_t>(i)].part = Part{};
        table.left(static_cast<uint64_t>(i));
    }
    bool nobody_keeps_it() const {
        for (const Game& g : games) {
            if (g.here && (g.part.on() || g.part.in() || g.part.tells() & (kComing | kStands))) return false;
        }
        return !table.on();
    }
};

void everybody_wins() {
    for (int n = 1; n <= 6; ++n) {
        Session s(n);
        s.begin();
        s.run(1);
        for (Game& g : s.games) CHECK(g.moved == 1 && g.part.in() && g.part.on());
        s.run(20);
        CHECK(s.table.on() && s.table.standing(s.now) == n);
        s.his_health = 0;
        s.run(2);
        for (Game& g : s.games) CHECK(g.part.on());  // the flag stays a moment after his death
        s.run(4);
        CHECK(s.nobody_keeps_it());
        for (Game& g : s.games) CHECK(g.ends == std::vector<End>{End::Won} && !g.part.stale() && g.moved == 1);
    }
}

void a_win_counts_for_the_fallen() {
    Session s(3);
    s.begin();
    s.run(5);
    s.fall(1);
    s.run(10);
    CHECK(s.games[1].part.in() && s.games[1].part.our_death() && !s.games[1].part.lost_with_us());
    s.his_health = 0;
    s.run(8);
    CHECK(s.nobody_keeps_it());
    for (Game& g : s.games) CHECK(g.ends == std::vector<End>{End::Won});
    CHECK(s.games[1].part.our_death() && !s.games[1].part.lost_with_us());  // free, and he stays dead for them
}

void lost_only_when_nobody_stands() {
    Session s(3);
    s.begin();
    s.run(5);
    s.fall(0);
    s.run(30);
    CHECK(s.table.on());
    s.fall(2);
    s.run(30);
    CHECK(s.table.on());
    s.fall(1);
    s.run(1);
    CHECK(s.table.on());
    s.run(2);
    CHECK(s.nobody_keeps_it());
    for (Game& g : s.games) CHECK(g.ends == std::vector<End>{End::Lost} && g.part.lost_with_us() && g.part.stale());
    for (int i = 0; i < 3; ++i) s.load(i, 5);
    s.run(1);
    for (Game& g : s.games) CHECK(!g.part.our_death() && !g.part.stale());
    // The second try.
    s.begin();
    s.run(1);
    for (Game& g : s.games) CHECK(g.part.in() && g.moved == 2);
    s.his_health = 0;
    s.run(8);
    for (Game& g : s.games) CHECK(g.ends.size() == 2 && g.ends[1] == End::Won);
}

void the_last_blow_of_both() {
    Session s(2);
    s.begin();
    s.run(5);
    s.fall(0);
    s.fall(1);
    s.his_health = 0;
    s.run(8);
    for (Game& g : s.games) CHECK(g.ends == std::vector<End>{End::Won});
}

void who_is_busy_or_elsewhere_stays() {
    Session s(4);
    s.games[1].sees.at_rest = false;  // in a fight of theirs
    s.games[2].sees = Sight{};        // in another map
    s.games[2].sees.standing = s.games[2].sees.at_rest = true;
    s.games[3].sees.at_rest = false;  // a menu, closed after a second
    s.begin();
    s.run(1);
    s.games[3].sees.at_rest = true;
    s.run(4);
    CHECK(s.games[0].part.in() && s.games[3].part.in() && s.games[3].moved == 1);
    CHECK(!s.games[1].part.in() && s.games[1].moved == 0 && s.games[1].part.on());
    CHECK(!s.games[2].part.in() && s.games[2].moved == 0 && !s.games[2].part.stale());
    s.fall(0);
    s.run(10);
    CHECK(s.table.on());
    s.fall(3);
    s.run(4);
    CHECK(s.nobody_keeps_it());  // the two outside do not keep it going
    CHECK(s.games[1].part.stale() && !s.games[1].part.our_death() && !s.games[2].part.stale());
    s.load(1, 3);
    CHECK(!s.games[1].part.stale());
}

void who_walks_in_takes_part() {
    Session s(2);
    s.games[1].sees.at_rest = false;
    s.begin();
    s.run(4);
    CHECK(!s.games[1].part.in());
    s.games[1].sees.in_hall = true;
    s.run(1);
    CHECK(s.games[1].part.in() && s.games[1].moved == 0);
    s.fall(0);
    s.run(10);
    CHECK(s.table.on());
}

void drop_outs_leave_no_trace() {
    // The starter's game crashes at once: nobody else came along.
    {
        Session s(3);
        s.games[0].sees = Sight{};
        s.games[0].sees.standing = true;
        s.games[2].sees.at_rest = false;
        s.begin();
        s.run(3);
        CHECK(s.table.standing(s.now) == 1);
        s.games[1].here = false;  // a crash: the session has not noticed yet
        s.run(5);
        CHECK(s.table.on());
        s.run(4);
        CHECK(s.nobody_keeps_it());
        CHECK(s.games[0].ends == std::vector<End>{End::Off} && s.games[2].ends == std::vector<End>{End::Off});
        s.load(2, 3);
        s.games[2].sees.at_rest = true;
        s.gone(1);
        s.begin();
        s.run(1);
        CHECK(s.games[2].part.in() && s.table.standing(s.now) == 1);
    }
    // One leaves: the others fight on.
    {
        Session s(3);
        s.begin();
        s.run(4);
        s.gone(2);
        s.run(20);
        CHECK(s.table.on() && s.table.standing(s.now) == 2);
        s.fall(0);
        s.fall(1);
        s.run(4);
        CHECK(s.nobody_keeps_it());
    }
    // One takes the bone out of it: a load, back in another map.
    {
        Session s(2);
        s.begin();
        s.run(4);
        s.load(0, 4, false);
        s.load(1, 4, false);
        s.run(3);
        CHECK(s.nobody_keeps_it());
        for (Game& g : s.games) CHECK(g.ends == std::vector<End>{End::Off} && !g.part.stale());
    }
    // The host is gone without a word: each guest's session ends (drop), or at the latest its silence.
    {
        Session s(3);
        s.begin();
        s.run(4);
        s.gone(0);
        s.games[1].part.drop();
        CHECK(!s.games[1].part.on() && s.games[1].part.take_end() == End::Off && s.games[1].part.stale());
        s.run(10);
        CHECK(s.games[2].part.on());
        s.run(7);
        CHECK(!s.games[2].part.on() && s.games[2].ends == std::vector<End>{End::Off});
        s.load(1, 3);
        s.load(2, 3);
        for (int i = 1; i < 3; ++i) CHECK(!s.games[static_cast<size_t>(i)].part.stale());
    }
}

void late_words_begin_nothing() {
    Part p;
    Sight s;
    s.in_map = s.standing = s.at_rest = true;
    s.health = 500;
    CHECK(p.heard(7, true, 1));
    CHECK(p.step(s, 1.1));
    p.ended(7, End::Lost, 2);
    p.step(s, 2.1);
    CHECK(!p.on() && p.take_end() == End::Lost && p.take_end() == End::None);
    CHECK(!p.heard(7, true, 2.2) && !p.on());   // a word of the fight that is over
    p.ended(8, End::Won, 2.3);                  // of one never heard of
    p.step(s, 2.4);
    CHECK(!p.on() && p.take_end() == End::None);
    CHECK(p.heard(8, false, 3) && !p.step(s, 3.1) && !p.in());  // late in the fight: not moved
    // Dead here from before (his copy reads 0 at once): no win.
    Part q;
    s.health = 0;
    q.heard(9, true, 1);
    for (double t = 1; t < 5; t += kFrame) q.step(s, t);
    CHECK(!(q.tells() & kSawDeath));
    // Whoever loads (the title screen, a journey) stands no more from the first moment of it.
    Part r;
    s.health = 500;
    r.heard(10, true, 1);
    CHECK(r.step(s, 1.1) && (r.tells() & kStands));
    s.loading = true;
    r.step(s, 1.2);
    CHECK(!(r.tells() & (kComing | kStands)));
}

// Everything at random; after it, whoever is left can fight again.
void at_random() {
    std::mt19937 rnd(20261229);
    const auto chance = [&](int of) { return rnd() % static_cast<unsigned>(of) == 0; };
    for (int round = 0; round < 3000; ++round) {
        const int n = 1 + static_cast<int>(rnd() % 6);
        Session s(n, 0.02 + (rnd() % 40) * 0.01);
        s.begin();
        for (int k = 0; k < 40 && s.table.on(); ++k) {
            const int i = static_cast<int>(rnd() % static_cast<unsigned>(n));
            Game& g = s.games[static_cast<size_t>(i)];
            if (g.here) {
                if (chance(4)) s.fall(i);
                else if (chance(6)) s.load(i, 2, chance(2));
                else if (i > 0 && chance(6)) chance(2) ? s.gone(i) : void(g.here = false);
                else if (chance(6)) g.sees.at_rest = !g.sees.at_rest && g.sees.standing;
            }
            if (chance(30)) s.his_health = 0;
            s.run((rnd() % 30) * 0.1);
        }
        for (int i = 0; i < n; ++i) s.fall(i);
        s.run(20);
        CHECK(s.nobody_keeps_it());
        const size_t before = s.games[0].ends.size();
        CHECK(before == 1);
        for (int i = 1; i < n; ++i) CHECK(!s.games[static_cast<size_t>(i)].here || s.games[static_cast<size_t>(i)].ends == s.games[0].ends);
        s.his_health = 1000;
        for (int i = 0; i < n; ++i) {
            if (s.games[static_cast<size_t>(i)].here) s.load(i, 1);
            else s.gone(i);
        }
        s.begin();
        s.run(2);
        for (Game& g : s.games) CHECK(!g.here || (g.part.in() && !g.part.our_death()));
        s.his_health = 0;
        s.run(8);
        for (Game& g : s.games) CHECK(!g.here || g.ends.back() == End::Won);
        CHECK(s.nobody_keeps_it());
    }
}

void older_games_and_the_scaling() {
    const Word quiet{}, old{true, false}, knows{true, true};
    CHECK(people_scaled(true, {}) && people_scaled(false, {}));  // alone, or the last older game has left
    CHECK(people_scaled(false, {knows, knows}));
    CHECK(!people_scaled(true, {knows, old}) && !people_scaled(true, {old, quiet}) && !people_scaled(true, {quiet, old}));
    // somebody comes in: nothing changes before their game has spoken, either way
    CHECK(people_scaled(true, {knows, quiet}) && !people_scaled(false, {knows, quiet}));
}

void who_of_the_people_is_scaled() {
    using namespace coop::foes;
    const uint32_t npc = kPersonSlot + 3;
    CHECK(person_foe(npc, 0, 6580) && person_foe(npc, 0, 1200300) && person_foe(npc, 0, 6560));  // Havel, a hunter, Kirk
    for (int e : kLautrecsThree) CHECK(person_foe(npc, 2, e) && person_foe(npc, -1, e) && lautrecs(e));
    for (int e : kInvaders) CHECK(person_foe(npc, 0, e) && person_foe(npc, -1, e) && !lautrecs(e));
    // Between an enemy's strength and a boss's: who is met as an invader. Not Havel, a hunter, the Hollowed Griggs, nobody.
    for (int e : kLautrecsThree) CHECK(duellist(e));
    for (int e : kInvaders) CHECK(duellist(e));
    for (int e : kHollows) CHECK(!duellist(e));
    CHECK(!duellist(0) && !duellist(-1) && !duellist(6000));
    for (int e : kHollows) CHECK(person_foe(npc, 2, e) && !lautrecs(e));
    CHECK(!person_foe(npc, 2, 6042) && !person_foe(npc, 2, 6288));  // Griggs as one knows him; Siegmeyer at Ash Lake
    CHECK(!person_foe(npc, 2, 6300) && !person_foe(npc, 2, 6320));  // Lautrec at Firelink, Patches: turned hostile or not
    CHECK(!person_foe(npc, 7, 6540) && !person_foe(npc, -1, 6580));  // a white sign's helper; no row to read
    // the players' characters, ours and the others', whatever their data say
    for (uint32_t slot : {0u, 1u, 3u, 63u, kPersonSlot - 1, kPersonSlot + kPersonSlots, 0xFFFFFFFFu}) {
        CHECK(!person_foe(slot, 0, 6580) && !person_foe(slot, 0, -1) && !person_foe(slot, 2, 6302));
    }
    CHECK(person_slot(kPersonSlot) && person_slot(kPersonSlot + kPersonSlots - 1));
}

void places() {
    for (int a = 0; a < 20; ++a) {
        for (int b = 0; b < a; ++b) {
            const Spot x = spot_of(a), y = spot_of(b);
            const float dx = x.across - y.across, dy = x.ahead - y.ahead;
            CHECK(dx * dx + dy * dy >= 1.4f * 1.4f);
        }
    }
    CHECK(spot_of(0).across == 0 && spot_of(0).ahead == 0 && spot_of(-3).ahead == 0);
}

}  // namespace

int main() {
    everybody_wins();
    a_win_counts_for_the_fallen();
    lost_only_when_nobody_stands();
    the_last_blow_of_both();
    who_is_busy_or_elsewhere_stays();
    who_walks_in_takes_part();
    drop_outs_leave_no_trace();
    late_words_begin_nothing();
    at_random();
    older_games_and_the_scaling();
    who_of_the_people_is_scaled();
    places();
    std::printf(g_failed ? "npcfight: %d check(s) FAILED\n" : "npcfight: all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
