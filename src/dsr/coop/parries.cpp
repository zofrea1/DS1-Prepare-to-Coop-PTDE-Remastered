// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "parries.h"

#include "fpsu_buildcfg.h"
#include "game.h"
#include "hook.h"
#include "log.h"
#include "world.h"
#if FPSU_DIAGNOSTICS
#include "remote.h"
#endif

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// Remastered's twin of PTDE's src/coop/parries.cpp, which tells the whole story: every game judges the parries on its
// own screen and tells nobody, and the enemy staggers only in the game that runs it. So the parrier's game tells the
// others (kParry), and the one that runs the enemy carries the parry out as if it had seen it itself.
//
// Remastered's code is the same with its own offsets (read 2026-12-25 in the unwrapped image): the judge 0x31D5D0 (PTDE
// 0x1024F90), the enemy's own function for a parry EnemyIns vt+0x478 0x32B660 (vt+0x234 0xE6B610), its hit handler
// vt+0x460 0x327C10 (vt+0x228 0xE80140), the players' 0x35A740 (0xE527C0), the controller's reaction ChrCtrl vt+0x58
// 0x37A280 (vt+0x2C 0xE33BF0), an empty hit 0x338DA0 (0x46D830), an animation's second 0x43F0B0. The tables are
// swapped, not the code: Arxan repairs code.

namespace coop::parries {

namespace {

constexpr uintptr_t kEnemyVtable = 0x1322E68;   // PTDE 0x0118979C EnemyIns
constexpr uintptr_t kPlayerVtable = 0x13251F0;  // PTDE 0x0118A5D4 PlayerIns
constexpr uintptr_t kTakesParry = 0x478;        // (who is parried, the parrier, the hit) -> al 1: parried
constexpr uintptr_t kTakesParryFn = 0x32B660;
constexpr uintptr_t kTakesHit = 0x460;  // (who is struck, who strikes, the hit)
constexpr uintptr_t kPlayerTakesHitFn = 0x35A740;
constexpr uintptr_t kReaction = 0x58;     // ChrCtrl's: (the controller, the hit): the damage type by the hit
constexpr uintptr_t kMakeHit = 0x338DA0;  // (the hit): an empty one
constexpr size_t kHitSize = 0x1C0;
constexpr uintptr_t kHitKind = 0x34;       // i32: 0x40 a parry
constexpr uintptr_t kHitDirection = 0xF0;  // from who strikes to who is struck, length 1
constexpr uintptr_t kHitParried = 0x168;   // two bytes: 1, 1 a parry that succeeded (PTDE +0x158)
constexpr uintptr_t kChrHandle = 0x8, kChrCtrl = 0x68, kChrManip = 0x70, kChrHp = 0x3E8, kChrOwnAi = 0x570;
constexpr uintptr_t kPersonOwnAi = 0x580;  // PTDE +0x418, a person's (PlayerIns vt+0xF8 returns it)
constexpr uintptr_t kChrNet = 0xDC;  // PTDE +0x78
constexpr uintptr_t kCtrlSet = 0x18, kCtrlQueue = 0x20, kCtrlAction = 0x48;
constexpr uintptr_t kActionId = 0x80, kActionSlot = 0x84;  // the animation it is in; its place in the queue
constexpr uintptr_t kActionFlags = 0xA0;                   // bit 2: its blow can be parried now
constexpr uintptr_t kActionParriedBy = 0x52C;              // the parrier's handle
constexpr uintptr_t kQueueEntry = 0xA8, kQueueSlots = 0x1F, kQueueMixer = 0x1460;
constexpr uintptr_t kMixerPlaces = 6, kPlayingAnim = 0x140;
constexpr uintptr_t kSetRecord = 0x78, kRecordInUse = 0x4C, kRecordControl = 0x8, kControlTime = 0x10;

std::atomic<bool> g_active{false}, g_on{true}, g_log{false};
std::mutex g_lock;  // hits may be judged off the game's main thread
struct Seen {
    uint16_t enemy = 0xFFFF;
    bool ours = false;  // by our own player
    bool runs = false;  // this game runs the enemy
    Motion motion;
};
std::vector<Seen> g_seen;  // since the last frame
Warded g_warded;           // under g_lock, as these two
int g_shut_out = 0;
struct Who {
    uint64_t id;
    std::string name;
};
// The game thread's.
std::vector<Who> g_who;  // the parriers of the words that wait
Asked g_asked;
Swings g_swings;

double now() {
    static const double freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / freq;
}
uintptr_t (*g_chr_of)(uint64_t player) = nullptr;

uintptr_t action_of(uintptr_t chr) {
    uintptr_t ctrl = 0, action = 0;
    return chr && read_ptr(chr + kChrCtrl, &ctrl) && ctrl && read_ptr(ctrl + kCtrlAction, &action) ? action : 0;
}

// The animation the character is in and the second in it, as the game's own steps find it: the action's place in the
// queue names what the mixer plays for it, and that names the record in the character's animation set.
Motion motion_of(uintptr_t chr) {
    uintptr_t ctrl = 0, action = 0, queue = 0, mixer = 0, playing = 0, set = 0, records = 0, control = 0;
    uint32_t id = 0, slot = 0, entry[2] = {}, name = 0, anim = 0, count = 0, use = 0;
    if (!chr || !read_ptr(chr + kChrCtrl, &ctrl) || !ctrl || !read_ptr(ctrl + kCtrlAction, &action) || !action ||
        !read32(action + kActionId, &id) || static_cast<int>(id) < 0) {
        return {};
    }
    const int number = static_cast<int>(id);
    if (!blow(number)) return {number, 0};  // (only a blow's second is asked for)
    if (!read32(action + kActionSlot, &slot) || slot >= kQueueSlots || !read_ptr(ctrl + kCtrlQueue, &queue) || !queue ||
        !read(queue + slot * kQueueEntry, &entry) || entry[0] != id || !read_ptr(queue + kQueueMixer, &mixer) ||
        !mixer) {
        return {};
    }
    const uint32_t place = entry[1] & 0xFFFF;
    if (place >= kMixerPlaces || !read_ptr(mixer + 8 + place * 8, &playing) || !playing || !read32(playing, &name) ||
        name != entry[1] || !read32(playing + kPlayingAnim, &anim) || !read_ptr(ctrl + kCtrlSet, &set) || !set ||
        !read32(set, &count) || (anim & 0xFFFF) >= count || !read_ptr(set + 8, &records) || !records) {
        return {};
    }
    const uintptr_t record = records + (anim & 0xFFFF) * kSetRecord;
    float second = 0;
    if (!read32(record, &name) || name != anim || !read32(record + kRecordInUse, &use) || !use ||
        !read_ptr(record + kRecordControl, &control) || !control || !read(control + kControlTime, &second)) {
        return {};
    }
    return second >= 0 && second < 1000 ? Motion{number, second} : Motion{};
}

bool open_to_parry(uintptr_t chr) {
    uint32_t flags = 0;
    const uintptr_t action = action_of(chr);
    return action && read32(action + kActionFlags, &flags) && (flags >> 2 & 1);
}

// Our game runs it: its own AI moves it here, not the network's.
bool runs(uintptr_t chr) {
    uintptr_t vt = 0, current = 0, own_ai = 0;
    return chr && read_ptr(chr, &vt) && read_ptr(chr + kChrManip, &current) &&
           read_ptr(chr + (vt == va(kPlayerVtable) ? kPersonOwnAi : kChrOwnAi), &own_ai) && current && current == own_ai;
}

uint16_t handle_of(uintptr_t chr) {
    uint32_t h = 0;
    return read32(chr + kChrNet, &h) && h <= 0xFFFF ? static_cast<uint16_t>(h) : uint16_t{0xFFFF};
}

using TakesParryFn = uint8_t(uintptr_t chr, uintptr_t by, uintptr_t hit);
uint8_t hk_takes_parry(uintptr_t chr, uintptr_t by, uintptr_t hit) {
    Seen s;
    if (g_active && world::fights_players(chr)) {  // before the enemy takes it: its animation is still the blow's
        s.enemy = handle_of(chr);
        s.ours = by && by == game::player();
        s.runs = runs(chr);
        s.motion = motion_of(chr);
    }
    const uint8_t parried = at<TakesParryFn>(kTakesParryFn)(chr, by, hit);
    if (parried && s.enemy != 0xFFFF && s.motion.number >= 0) {
        const std::lock_guard lock(g_lock);
        if (g_seen.size() < 32) g_seen.push_back(s);
        if (g_on && s.ours && !s.runs) g_warded.add(s.enemy, s.motion, now());
    }
    return parried;
}

using TakesHitFn = void(uintptr_t chr, uintptr_t by, uintptr_t hit);
void hk_player_takes_hit(uintptr_t chr, uintptr_t by, uintptr_t hit) {
    if (g_active && g_on && by && chr == game::player() && world::fights_players(by)) {
        const uint16_t enemy = handle_of(by);
        const Motion m = motion_of(by);
        const std::lock_guard lock(g_lock);
        if (m.number >= 0 && g_warded.holds(enemy, m, now())) {
            ++g_shut_out;
            return;
        }
    }
    at<TakesHitFn>(kPlayerTakesHitFn)(chr, by, hit);
}

// The enemy is parried by that character: what the judge does and the enemy's own function once its test of the
// direction has passed; the parrier's game has made the tests.
bool carry_out(uintptr_t chr, uintptr_t by) {
    uintptr_t ctrl = 0, table = 0, reaction = 0, takes_hit = 0;
    uint32_t hp = 0, handle = 0;
    const uintptr_t action = action_of(chr);
    if (!action || !by || !read32(chr + kChrHp, &hp) || static_cast<int>(hp) <= 0 ||
        !read32(by + kChrHandle, &handle) || !read_ptr(chr + kChrCtrl, &ctrl) || !read_ptr(ctrl, &table) ||
        !read_ptr(table + kReaction, &reaction) || !read_ptr(chr, &table) || !read_ptr(table + kTakesHit, &takes_hit)) {
        return false;
    }
    alignas(16) uint8_t hit[kHitSize + 0x40] = {};
    at<void(void*)>(kMakeHit)(hit);
    const int32_t kind = 0x40;
    std::memcpy(hit + kHitKind, &kind, sizeof(kind));
    game::Vec3 from{}, to{};
    if (game::chr_position(by, &from) && game::chr_position(chr, &to)) {
        const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z, d = std::sqrt(x * x + y * y + z * z);
        const float direction[4] = {d > 0 ? x / d : 0, d > 0 ? y / d : 0, d > 0 ? z / d : 0, 0};
        std::memcpy(hit + kHitDirection, direction, sizeof(direction));
    }
    *ptr<uint32_t>(action + kActionParriedBy) = handle;
    reinterpret_cast<void (*)(uintptr_t, void*)>(reaction)(ctrl, hit);
    hit[kHitParried] = hit[kHitParried + 1] = 1;
    reinterpret_cast<void (*)(uintptr_t, uintptr_t, void*)>(takes_hit)(chr, by, hit);
    return true;
}

std::string text(uint16_t enemy, const Motion& m) {
    char s[64];
    std::snprintf(s, sizeof(s), "%04X in %d at %.2f s", enemy, m.number, m.second);
    return s;
}

void forget() {
    {
        const std::lock_guard lock(g_lock);
        g_seen.clear();
        g_warded.clear();
        g_shut_out = 0;
    }
    g_who.clear();
    g_asked.clear();
    g_swings.clear();
}

#if FPSU_DIAGNOSTICS
std::atomic<bool> g_alone{false}, g_parry_now{false};  // "parry alone 1", "parry now"
std::atomic<bool> g_heal{false};                       // "parry heal 1": our health is filled up at every look (tests of many blows)
void test_tick(const std::vector<world::EnemyHere>& here, double t);
#endif

}  // namespace

void tick(bool active, void (*send)(uint16_t enemy, const Motion& motion), uintptr_t (*chr_of)(uint64_t player)) {
    g_chr_of = chr_of;
#if FPSU_DIAGNOSTICS
    active = active || (g_alone && game::in_game() && !game::loading());
#endif
    if (active != g_active) {
        g_active = active;
        forget();
    }
    if (!active) return;
    const double t = now();
    const std::vector<world::EnemyHere> here = world::enemies_here();
    {
        const std::lock_guard lock(g_lock);
        for (const world::EnemyHere& e : here) {
            const Motion m = motion_of(e.chr);
            g_swings.see(e.handle, m, open_to_parry(e.chr), t);
            g_warded.see(e.handle, m);
        }
    }
    g_swings.looked(t);
#if FPSU_DIAGNOSTICS
    test_tick(here, t);
#endif
    std::vector<Seen> seen;
    int shut_out = 0;
    {
        const std::lock_guard lock(g_lock);
        seen.swap(g_seen);
        std::swap(shut_out, g_shut_out);
    }
    if (shut_out) LOG_INFO("[coop] Parry: the blow we had parried met us after all: no harm");
    for (const Seen& s : seen) {
        if (s.ours && !s.runs && g_on && !parries::stagger(s.motion.number)) {
            send(s.enemy, s.motion);
            g_asked.add({0, s.enemy, s.motion, t});  // (it may come to us while the word is on its way)
            LOG_INFO("[coop] Parry: ours of %s; another game runs it, and is told", text(s.enemy, s.motion).c_str());
            continue;
        }
        g_swings.done(s.enemy, s.motion, t);
        if (g_log) {
            LOG_INFO("[coop] Parry: %s of %s, which %s", s.ours ? "ours" : "another player's, seen here,",
                     text(s.enemy, s.motion).c_str(), s.runs ? "this game runs" : "another game runs");
        }
    }
    if (g_asked.empty()) return;
    const auto chr_by = [&here](uint16_t handle) {
        for (const world::EnemyHere& e : here) {
            if (e.handle == handle) return e.chr;
        }
        return uintptr_t{0};
    };
    for (const Asked::Answer& a : g_asked.settle(&g_swings, [&](uint16_t h) { return runs(chr_by(h)); }, t)) {
        const uintptr_t chr = chr_by(a.parry.enemy);
        const Motion m = motion_of(chr);
        const bool own = a.parry.from == 0;
        const char* name = own ? "our player" : "?";
        for (const Who& w : g_who) {
            if (!own && w.id == a.parry.from) name = w.name.c_str();
        }
        // (Whose character it is, asked now: since the word came they may have left, and it with them.)
        const bool good = a.say == Swings::Say::Parried;
        const bool done = good && g_chr_of && carry_out(chr, own ? game::player() : g_chr_of(a.parry.from));
        LOG_INFO("[coop] Parry: %s parried %s; here it is in %d at %.2f s: %s", name,
                 text(a.parry.enemy, a.parry.motion).c_str(), m.number, m.second,
                 good && !done ? "it has fallen, or they are not here" : parries::text(a.say));
    }
}

void told(uint64_t from, const char* name, uint16_t enemy, const Motion& motion) {
    if (!g_active || !g_on || !from || enemy == 0xFFFF || motion.number < 0 || !(motion.second >= 0 && motion.second < 1000))
        return;
    Who* who = nullptr;
    for (Who& w : g_who) {
        if (w.id == from) who = &w;
    }
    if (!who) who = &g_who.emplace_back(Who{from, {}});
    who->name = name;
    g_asked.add({from, enemy, motion, now()});
}

#if FPSU_DIAGNOSTICS
namespace {
// "parry auto MS N": the next N blows of the nearest enemy, once each blow's opening is known from an earlier swing.
struct Auto {
    std::atomic<int> left{0};
    std::atomic<int> before_ms{0};
    std::unordered_map<int, float> opens;  // animation -> the second it could be parried from
    uint16_t enemy = 0xFFFF;
    Motion last;
    bool pressed = false;
} g_auto;

void test_tick(const std::vector<world::EnemyHere>& here, double) {
    const uintptr_t me = game::player();
    game::Vec3 at{}, p{};
    if (!me || !game::chr_position(me, &at)) return;
    if (g_heal) {
        int* hp = reinterpret_cast<int*>(me + 0x3E8);  // and the most behind it
        if (hp[0] > 0 && hp[0] < hp[1]) hp[0] = hp[1];
    }
    uintptr_t nearest = 0;
    float least = 36.0f;  // 6 m
    uint16_t handle = 0xFFFF;
    for (const world::EnemyHere& e : here) {
        const Motion m = motion_of(e.chr);
        if (m.number >= 0 && m.number != 2100 && open_to_parry(e.chr)) g_auto.opens.emplace(m.number, m.second);  // (2100: the stagger)
        if (!game::chr_position(e.chr, &p)) continue;
        const float d = (p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z);
        if (d < least) least = d, nearest = e.chr, handle = e.handle;
    }
    if (!nearest) return;
    const Motion m = motion_of(nearest);
    if (g_parry_now.exchange(false)) {
        const bool done = carry_out(nearest, me);
        LOG_INFO("[coop] parry now: %s, %s: %s", text(handle, m).c_str(),
                 runs(nearest) ? "we run it" : "another game runs it", done ? "carried out" : "not carried out");
    }
    if (g_log && m.number != g_auto.last.number) LOG_INFO("[coop] parry log: %s", text(handle, m).c_str());
    if (handle != g_auto.enemy || !goes_on(g_auto.last, m)) g_auto.pressed = false;
    g_auto.enemy = handle, g_auto.last = m;
    if (g_auto.left <= 0) return;
    const auto it = g_auto.opens.find(m.number);
    if (g_auto.pressed || it == g_auto.opens.end() || m.second < it->second - g_auto.before_ms / 1000.0f ||
        m.second > it->second) {
        return;
    }
    g_auto.pressed = true;
    --g_auto.left;
    remote_queue("pad none 120 255 0");
    LOG_INFO("[coop] parry auto: %s, open from %.2f s: L2 pressed (%d to go; %s)", text(handle, m).c_str(), it->second,
             g_auto.left.load(), runs(nearest) ? "we run it" : "another game runs it");
}
}  // namespace

bool command(const char* line, char* reply, size_t size) {
    int a = 0, b = 0;
    if (sscanf_s(line, "parries %d", &a) == 1) {
        g_on = a != 0;
        std::snprintf(reply, size, "parries %d", a != 0);
        return true;
    }
    if (sscanf_s(line, "parry log %d", &a) == 1) {
        g_log = a != 0;
        std::snprintf(reply, size, "parry log %d", a != 0);
        return true;
    }
    if (sscanf_s(line, "parry alone %d", &a) == 1) {
        g_alone = a != 0;
        std::snprintf(reply, size, "parry alone %d", a != 0);
        return true;
    }
    if (sscanf_s(line, "parry heal %d", &a) == 1) {
        g_heal = a != 0;
        std::snprintf(reply, size, "parry heal %d", a != 0);
        return true;
    }
    if (std::strcmp(line, "parry now") == 0) {
        g_parry_now = true;
        std::snprintf(reply, size, "parry now: in the log");
        return true;
    }
    if (sscanf_s(line, "parry auto %d %d", &a, &b) == 2) {
        g_auto.before_ms = a;
        g_auto.left = b;
        std::snprintf(reply, size, "parry auto: %d blow(s), %d ms before each opens", b, a);
        return true;
    }
    return false;
}
#else
bool command(const char*, char*, size_t) { return false; }
#endif

bool install() {
    const bool parry =
        swap_pointer(kEnemyVtable + kTakesParry, kTakesParryFn, reinterpret_cast<const void*>(&hk_takes_parry));
    if (parry && !swap_pointer(kPlayerVtable + kTakesParry, kTakesParryFn, reinterpret_cast<const void*>(&hk_takes_parry)))
        LOG_ERROR("[coop] Parries: the players' table did not match: those of the people who fight us stay the game's own");
    const bool blow = parry && swap_pointer(kPlayerVtable + kTakesHit, kPlayerTakesHitFn,
                                            reinterpret_cast<const void*>(&hk_player_takes_hit));
    if (!blow) {
        LOG_ERROR(
            "[coop] Parries: the game's tables did not match (%s: %s): a parry counts only when the game that runs the "
            "enemy sees it",
            parry ? "the players'" : "the enemies'", last_error());
    }
    g_on = parry;
    return blow;
}

}  // namespace coop::parries
