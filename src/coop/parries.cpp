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

// Every game judges the parries on its own screen, and tells nobody (read 2026-12-25). A parry is a hit of the kind
// 0x40 that the parrier's weapon makes on the enemy (0x1024F90, the judge of one character's hit on another); it counts
// while the enemy's blow is open to it (its animation's event 0, type 5: the action controller's bit 2), and that is a
// thirtieth of a second in nearly every blow. The enemy's own function takes it (EnemyIns vt+0x234, 0xE6B610: 1 when it
// came from the front): it notes the parrier and gives the enemy's controller the damage type 5. That is read at the
// enemy's next action step, by the script that plays the stagger, and only in the game that runs the enemy. No packet
// carries it: with the hit's bytes +0x158 and +0x159 set, the enemy's hit handler (vt+0x228) sends nothing and takes no
// health.
//
// So a guest's parry of an enemy that another game runs counted only if that game saw the guest's copy parry as well,
// at the same moment of the blow. The two pictures are apart by the way there and back: the guest parries what they
// see, one way late, and their copy does it over there another way later, when the blow can no longer be parried. The
// guest saw a good parry, and the enemy went on.
//
// Now the parrier's game tells the others (kParry): which enemy, which of its animations, and the second in it. The one
// that runs the enemy carries the parry out as the judge does it, by the game's own functions, and the script does the
// rest. One swing is parried once, whoever saw it and however often. The runner's picture is ahead: when the word comes
// the blow may be over there and the next one begun, so each game keeps the last animations of the enemies here and
// when in them a blow could be parried (src/shared/parries.h). By that the runner sees that the parry was a good one.
// Copies are remembered too: whoever gets the enemy just then knows the swing.
//
// Until the runner's word is back the copy here swings on, and its blow may meet the parrier after all, whose own game
// takes their health. In a game alone the stagger ends the blow at once; here a blow that our player has parried is let
// through without harm (PlayerIns vt+0x228).
//
// Riposte and backstab need nothing: a throw begins in the striker's own game and is told by the game's packets.
// Parries between players are the game's own (it tells those).

namespace coop::parries {

namespace {

constexpr uint32_t kEnemyVtable = 0x0118979C;   // EnemyIns
constexpr uint32_t kPlayerVtable = 0x0118A5D4;  // PlayerIns
constexpr uint32_t kTakesParry = 0x234;         // thiscall(who is parried; the parrier, the hit) -> al 1: parried
constexpr uint32_t kTakesParryFn = 0x00E6B610;
constexpr uint32_t kTakesHit = 0x228;  // thiscall(who is struck; who strikes, the hit)
constexpr uint32_t kPlayerTakesHitFn = 0x00E527C0;
constexpr uint32_t kReaction = 0x2C;       // ChrCtrl's: thiscall(the controller; the hit): the damage type by the hit
constexpr uint32_t kMakeHit = 0x0046D830;  // esi = the hit: an empty one
constexpr size_t kHitSize = 0x190;
constexpr uint32_t kHitKind = 0x34;       // i32: 0x40 a parry
constexpr uint32_t kHitDirection = 0xF0;  // from who strikes to who is struck, length 1
constexpr uint32_t kHitParried = 0x158;   // two bytes: 1, 1 a parry that succeeded
constexpr uint32_t kChrHandle = 0x4, kChrCtrl = 0x28, kChrManip = 0x2C, kChrHp = 0x2D4, kChrOwnAi = 0x410;
constexpr uint32_t kPersonOwnAi = 0x418;  // a person's (PlayerIns; vt+0x64, 0xE480B0)
constexpr uint32_t kCtrlSet = 0x14, kCtrlQueue = 0x18, kCtrlAction = 0x2C;
constexpr uint32_t kActionId = 0x60, kActionSlot = 0x64;  // the animation it is in; its place in the queue
constexpr uint32_t kActionFlags = 0x80;                   // bit 2: its blow can be parried now
constexpr uint32_t kActionParriedBy = 0x4FC;              // the parrier's handle
constexpr uint32_t kQueueEntry = 0x9C, kQueueSlots = 0x1D, kQueueMixer = 0x11B0;
constexpr uint32_t kMixerPlaces = 6, kPlayingAnim = 0x128;
constexpr uint32_t kSetRecord = 0x60, kRecordInUse = 0x34, kRecordControl = 0x4, kControlTime = 0x8;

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
uint32_t (*g_chr_of)(uint64_t player) = nullptr;

uint32_t action_of(uint32_t chr) {
    uint32_t ctrl = 0, action = 0;
    return chr && read32(chr + kChrCtrl, &ctrl) && ctrl && read32(ctrl + kCtrlAction, &action) ? action : 0;
}

// The animation the character is in and the second in it, as the game's own steps find it: the action's place in the
// queue names what the mixer plays for it, and that names the record in the character's animation set.
Motion motion_of(uint32_t chr) {
    uint32_t ctrl = 0, action = 0, id = 0, slot = 0, queue = 0, entry[2] = {}, mixer = 0, playing = 0, name = 0,
             anim = 0;
    uint32_t set = 0, count = 0, records = 0, use = 0, control = 0, time = 0;
    if (!chr || !read32(chr + kChrCtrl, &ctrl) || !ctrl || !read32(ctrl + kCtrlAction, &action) || !action ||
        !read32(action + kActionId, &id) || static_cast<int>(id) < 0) {
        return {};
    }
    const int number = static_cast<int>(id);
    if (!blow(number)) return {number, 0};  // (only a blow's second is asked for)
    if (!read32(action + kActionSlot, &slot) || slot >= kQueueSlots || !read32(ctrl + kCtrlQueue, &queue) || !queue ||
        !read32(queue + slot * kQueueEntry, &entry[0]) || entry[0] != id ||
        !read32(queue + slot * kQueueEntry + 4, &entry[1]) || !read32(queue + kQueueMixer, &mixer) || !mixer) {
        return {};
    }
    const uint32_t place = entry[1] & 0xFFFF;
    if (place >= kMixerPlaces || !read32(mixer + 4 + place * 4, &playing) || !playing || !read32(playing, &name) ||
        name != entry[1] || !read32(playing + kPlayingAnim, &anim) || !read32(ctrl + kCtrlSet, &set) || !set ||
        !read32(set, &count) || (anim & 0xFFFF) >= count || !read32(set + 4, &records) || !records) {
        return {};
    }
    const uint32_t record = records + (anim & 0xFFFF) * kSetRecord;
    if (!read32(record, &name) || name != anim || !read32(record + kRecordInUse, &use) || !use ||
        !read32(record + kRecordControl, &control) || !control || !read32(control + kControlTime, &time)) {
        return {};
    }
    float second = 0;
    std::memcpy(&second, &time, sizeof(second));
    return second >= 0 && second < 1000 ? Motion{number, second} : Motion{};
}

bool open_to_parry(uint32_t chr) {
    uint32_t flags = 0;
    const uint32_t action = action_of(chr);
    return action && read32(action + kActionFlags, &flags) && (flags >> 2 & 1);
}

// Our game runs it: its own AI moves it here, not the network's.
bool runs(uint32_t chr) {
    uint32_t vt = 0, current = 0, own_ai = 0;
    return chr && read32(chr, &vt) && read32(chr + kChrManip, &current) &&
           read32(chr + (vt == kPlayerVtable ? kPersonOwnAi : kChrOwnAi), &own_ai) && current && current == own_ai;
}

uint16_t handle_of(uint32_t chr) {
    uint32_t h = 0;
    return read32(chr + 0x78, &h) && h <= 0xFFFF ? static_cast<uint16_t>(h) : uint16_t{0xFFFF};
}

using TakesParryFn = uint32_t(__thiscall*)(uint32_t chr, uint32_t by, uint32_t hit);
uint32_t __fastcall hk_takes_parry(uint32_t chr, void*, uint32_t by, uint32_t hit) {
    Seen s;
    if (g_active && world::fights_players(chr)) {  // before the enemy takes it: its animation is still the blow's
        s.enemy = handle_of(chr);
        s.ours = by && by == game::player();
        s.runs = runs(chr);
        s.motion = motion_of(chr);
    }
    const uint32_t parried = reinterpret_cast<TakesParryFn>(kTakesParryFn)(chr, by, hit);
    if ((parried & 0xFF) && s.enemy != 0xFFFF && s.motion.number >= 0) {
        const std::lock_guard lock(g_lock);
        if (g_seen.size() < 32) g_seen.push_back(s);
        if (g_on && s.ours && !s.runs) g_warded.add(s.enemy, s.motion, now());
    }
    return parried;
}

using TakesHitFn = void(__thiscall*)(uint32_t chr, uint32_t by, uint32_t hit);
void __fastcall hk_player_takes_hit(uint32_t chr, void*, uint32_t by, uint32_t hit) {
    if (g_active && g_on && by && chr == game::player() && world::fights_players(by)) {
        const uint16_t enemy = handle_of(by);
        const Motion m = motion_of(by);
        const std::lock_guard lock(g_lock);
        if (m.number >= 0 && g_warded.holds(enemy, m, now())) {
            ++g_shut_out;
            return;
        }
    }
    reinterpret_cast<TakesHitFn>(kPlayerTakesHitFn)(chr, by, hit);
}

void make_hit(void* hit) {
    __asm {
        push esi
        mov esi, hit
        mov eax, kMakeHit
        call eax
        pop esi
    }
}

// The enemy is parried by that character: what the judge does (0x10254E8 to 0x1025560) and the enemy's own function
// (0xE6B610) once its test of the direction has passed; the parrier's game has made the tests.
bool carry_out(uint32_t chr, uint32_t by) {
    uint32_t hp = 0, ctrl = 0, handle = 0, table = 0, reaction = 0, takes_hit = 0;
    const uint32_t action = action_of(chr);
    if (!action || !by || !read32(chr + kChrHp, &hp) || static_cast<int>(hp) <= 0 ||
        !read32(by + kChrHandle, &handle) || !read32(chr + kChrCtrl, &ctrl) || !read32(ctrl, &table) ||
        !read32(table + kReaction, &reaction) || !read32(chr, &table) || !read32(table + kTakesHit, &takes_hit)) {
        return false;
    }
    alignas(16) uint8_t hit[kHitSize + 0x20] = {};
    make_hit(hit);
    const int32_t kind = 0x40;
    std::memcpy(hit + kHitKind, &kind, sizeof(kind));
    game::Vec3 from{}, to{};
    if (game::chr_position(by, &from) && game::chr_position(chr, &to)) {
        const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z, d = std::sqrt(x * x + y * y + z * z);
        const float direction[4] = {d > 0 ? x / d : 0, d > 0 ? y / d : 0, d > 0 ? z / d : 0, 0};
        std::memcpy(hit + kHitDirection, direction, sizeof(direction));
    }
    *ptr<uint32_t>(action + kActionParriedBy) = handle;
    const uint32_t h = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(hit));
    reinterpret_cast<void(__thiscall*)(uint32_t, uint32_t)>(reaction)(ctrl, h);
    hit[kHitParried] = hit[kHitParried + 1] = 1;
    reinterpret_cast<TakesHitFn>(takes_hit)(chr, by, h);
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
void test_tick(const std::vector<world::EnemyHere>& here, double t);
#endif

}  // namespace

void tick(bool active, void (*send)(uint16_t enemy, const Motion& motion), uint32_t (*chr_of)(uint64_t player)) {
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
        return uint32_t{0};
    };
    for (const Asked::Answer& a : g_asked.settle(&g_swings, [&](uint16_t h) { return runs(chr_by(h)); }, t)) {
        const uint32_t chr = chr_by(a.parry.enemy);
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
    const uint32_t me = game::player();
    game::Vec3 at{}, p{};
    if (!me || !game::chr_position(me, &at)) return;
    uint32_t nearest = 0;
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
            "[coop] Parries: the game's tables did not match (%s): a parry counts only when the game that runs the "
            "enemy sees it",
            parry ? "the players'" : "the enemies'");
    }
    g_on = parry;
    return blow;
}

}  // namespace coop::parries
