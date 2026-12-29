// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "deadlist.h"

// Remastered port of src/coop/deadlist.cpp (FOUNDATION.md): the same rules, structure and comments; what the x64
// game forces is changed and its PTDE value kept in a comment. Addresses and offsets: ds1sc-re/remastered-port/
// map-world.md.

#include "game.h"
#include "hook.h"
#include "knell.h"
#include "log.h"
#include "npcfight.h"
#include "../../shared/lostfight.h"
#include "rules.h"
#include "spectate.h"
#include "world.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace coop::deadlist {

namespace {

// The "CHR " list: {'CHR ', version}, then for each character set (a map block's characters) {key, record size,
// count, a bit per character: dead}, ending with key -1. WorldChrMan 0xE3E540 builds it (0xE42080 per set: HP <= 0
// and not left out by its param, +0x149 bit 3); a host sends it to a summoned phantom when it joins (0xD30910,
// packet 15). A map load applies it to the sets it finds (0xE40EC0 from 0xEFCE7A -> 0xE44150: each marked
// character is killed in its dead pose through 0xE6B4E0) and frees it (0xEB9580): GameMan's own-world copy in the
// own world (GameMan+0xB4F), the host's copy in someone else's. In vanilla the host's copy is only ever the one
// from the join, used up by the phantom's arrival, and a death clears the own world's (ClearMyWorldState, before
// WarpNextStageKick), so every death reload brought the world's dead back in that player's game alone.
// Remastered (map-world.md): the same list, built by 0x372C20 (0x36ADE0 per set) with the same tags and layout;
// GameMan's two copies are a size and a pointer each, set through 0x2CAED0 (-> 0x2C7900, GameMan's heap) and freed
// through 0x2CAEB0 (-> 0x2C7860), both of which find GameMan themselves.
constexpr uintptr_t kWorldChrManVar = 0x1C77E50;  // PTDE 0x0137D644
constexpr uintptr_t kBuildList = 0x372C20;  // PTDE 0x00E3E540: (rcx WorldChrMan, rdx out) -> size; out 0: size only
constexpr uintptr_t kSetList = 0x2CAED0;    // PTDE 0x00EB9910: (ecx size, rdx data, r8b own world): GameMan's copy
                                            // replaced
constexpr uintptr_t kFreeList = 0x2CAEB0;   // PTDE 0x00EB9580: (cl own world): GameMan's copy freed
constexpr uintptr_t kGmHostList = 0xBF4;    // GameMan: the host's copy (size; its data [+0xBF8]); PTDE 0xBC4
constexpr uintptr_t kGmOwnList = 0xC00;     // GameMan: the own world's copy (size; its data [+0xC08]); PTDE 0xBCC
constexpr uint32_t kMagic = 0x43485220, kVersion = 0x10080300, kEnd = 0xFFFFFFFF;

struct Set {
    uint32_t key = 0;
    uint32_t n = 0;
    std::vector<uint8_t> dead;  // a bit per character
};
using List = std::vector<Set>;

List g_host;                       // a guest: the host's latest list during our death
std::map<uint64_t, List> g_mates;  // the host: each guest's latest list during our death
bool g_dead = false;               // we are dead (tick)
bool g_rested = false;             // a rest came during our death: the world started over everywhere
List g_ours;                       // our own list when our respawn warp went
bool g_armed = false;              // a reload is still to take the list we gave the game
bool g_armed_own = false;          // ... the own world's copy (we host), else the host's copy (a guest)
bool g_loading_seen = false;       // a load began since
List g_given;                      // the list we last handed the game (give, keep_for_load)
// The boss fight that was lost with our death (lostfight.h): its characters are in no list of this load.
List g_lost;
std::set<uint32_t> g_lost_nets;    // ... by net handle
// The sets of g_given still to apply after our reload took it (late_tick), and whether the first frame in the world
// after it has been seen.
List g_late;
bool g_taken = false;              // g_given was taken by our last load (listed_dead)
bool g_late_started = false;
int g_late_sets = 0, g_late_kills = 0;

double now() { return GetTickCount64() / 1000.0; }

// ---- hurt enemies: {kHurtMagic, count}, then {net handle, HP, max HP} each. The net handle (chr+0xDC, PTDE +0x78:
// block << 11 | place in the block) is what the game's own HP and damage sync use to name an enemy in every game.
constexpr uint32_t kHurtMagic = 0x54525548;  // 'HURT'
constexpr uintptr_t kEnemyVtable = 0x1322E68;  // PTDE 0x0118979C
constexpr uintptr_t kSetHp = 0x322910;         // PTDE 0x00E688E0: (rcx chr, edx hp)
constexpr double kHurtReport = 20.0;         // after our reload: the enemies still to put back are logged (and wait on)
struct Hurt {
    int32_t hp = 0;
    int32_t max_hp = 0;
};
using HurtList = std::map<uint32_t, Hurt>;   // net handle -> health
HurtList g_host_hurt;                         // a guest: the host's hurt enemies during our death
std::map<uint64_t, HurtList> g_mates_hurt;   // the host: each guest's
HurtList g_hurt_apply;                        // what our reload is to put back
// The host: our own hurt enemies as our death's respawn warp went. Our game decides every enemy's health for the
// others (the guests' copies take its numbers), so its list is the world's up to then; the guests' lists add what was
// lost while ours was gone (a share left out of theirs while it settles is not lost with it).
HurtList g_own_hurt;
std::set<uint32_t> g_own_loaded;              // the host: every enemy our game had as our respawn warp went
HurtList g_hurt_left;                         // an earlier reload's, still waiting when the next kept load began
double g_hurt_until = 0;                      // 0: nothing to put back; else when the ones left are logged
bool g_hurt_armed = false;                    // our respawn warp went with the world kept; lists still come in
bool g_hurt_loaded = false;                   // ... and our load has begun since (the old world is gone)
bool g_hurt_in_world = false;                 // ... and we have stood in the reloaded world since
bool g_hurt_reported = false;                 // the ones left after kHurtReport were logged
bool g_hurt_own = false;                      // the reload is in our own world (we host)
double g_hurt_loaded_at = 0;                  // when our reload ended
int g_hurt_applied = 0;                       // put back
int g_hurt_low = 0;                           // found already at or below their share here (the host's report, say)
int g_hurt_dead = 0;                          // found dead here

bool parse_hurt(const uint8_t* d, size_t size, HurtList* out) {
    out->clear();
    uint32_t head[2];
    if (!d || size < 8) return false;
    std::memcpy(head, d, 8);
    if (head[0] != kHurtMagic || head[1] > 4096 || size < 8 + head[1] * 12ull) return false;
    for (uint32_t i = 0; i < head[1]; ++i) {
        int32_t w[3];
        std::memcpy(w, d + 8 + i * 12, 12);
        if (w[1] > 0 && w[2] > 0 && w[1] < w[2]) (*out)[static_cast<uint32_t>(w[0])] = Hurt{w[1], w[2]};
    }
    return true;
}

// Our character for a net handle, as the damage packets find it (0x371B50; PTDE 0xE413B0): WorldChrMan+0x440 + block
// * 8 (PTDE +0x240 + block * 4), the set's count at +0, its entries at [+8], 0x38 bytes each (PTDE [+4], 0x20).
uintptr_t chr_by_net(uint32_t handle) {
    uintptr_t wcm = 0, set = 0, entries = 0, chr = 0;
    uint32_t n = 0, own = 0;
    const uint32_t block = (handle >> 11) & 0x1F, at = handle & 0x7FF;
    if (block > 0x1C || !read_ptr(va(kWorldChrManVar), &wcm) || !wcm || !read_ptr(wcm + 0x440 + block * 8, &set) ||
        !set || !read32(set, &n) || at >= n || !read_ptr(set + 8, &entries) ||
        !read_ptr(entries + at * 0x38, &chr) || !chr || !read32(chr + 0xDC, &own) || own != handle) {
        return 0;
    }
    return chr;
}

void set_hp(uintptr_t chr, int hp) {
    using SetHpFn = void (*)(uintptr_t, int);
    __try {
        reinterpret_cast<SetHpFn>(va(kSetHp))(chr, hp);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The lowest health any list gives an enemy (its share of its max HP).
void merge_hurt(HurtList* base, const HurtList& add) {
    for (const auto& [h, v] : add) {
        auto it = base->find(h);
        if (it == base->end() || static_cast<double>(v.hp) * it->second.max_hp <
                                     static_cast<double>(it->second.hp) * v.max_hp) {
            (*base)[h] = v;
        }
    }
}

// The host's reload: our own list for every enemy our game had as the respawn warp went (g_own_loaded: its numbers
// are the world's, hurt or whole, and a guest's copy of such an enemy holds our number for our max, which need not
// be theirs), and the guests' for the others, which only their games had: one our game lost as we walked away while
// a guest fought it on (review 3.5.1-3: 097ac4e had the guests leave out every enemy we had reported since their
// last load, and with it these).
void collect_hurt(bool own) {
    g_hurt_apply.clear();
    if (own) {
        g_hurt_apply = g_own_hurt;
        for (const auto& [id, mate] : g_mates_hurt) {
            HurtList theirs;
            for (const auto& [h, v] : mate) {
                if (!g_own_loaded.count(h)) theirs[h] = v;
            }
            merge_hurt(&g_hurt_apply, theirs);
        }
    } else {
        g_hurt_apply = g_host_hurt;
    }
    merge_hurt(&g_hurt_apply, g_hurt_left);
    for (uint32_t net : g_lost_nets) g_hurt_apply.erase(net);
}

// The put-back is over (`why` null: every enemy on the list was found here): its line, and nothing left to do.
void hurt_end(const char* why) {
    const unsigned left = static_cast<unsigned>(g_hurt_apply.size());
    if (left || g_hurt_applied || g_hurt_low || g_hurt_dead) {
        LOG_INFO("[coop] Our reload put back the health of %d hurt enemies (%u not found here%s%s; %d already at or "
                 "below their share here, %d dead here)", g_hurt_applied, left, why ? ": " : "", why ? why : "",
                 g_hurt_low, g_hurt_dead);
    }
    g_hurt_apply.clear();
    g_hurt_left.clear();
    g_hurt_until = 0;
    g_hurt_armed = false;
    g_hurt_in_world = false;
    g_hurt_reported = false;
    g_hurt_applied = g_hurt_low = g_hurt_dead = 0;
}

// A new put-back begins (a death's reload or the Death Knell's load): it waits for that load. The world is kept
// through it, so the enemies an earlier put-back still waits for go on waiting in this one (g_hurt_left, merged into
// its list).
void hurt_begin(bool own_world) {
    g_hurt_left.clear();
    if (g_hurt_until != 0 && !g_hurt_apply.empty()) {
        g_hurt_left = g_hurt_apply;
        LOG_INFO("[coop] %u hurt enemies our last reload had still to put back wait on through this load (the world is "
                 "kept)", static_cast<unsigned>(g_hurt_left.size()));
    }
    g_hurt_apply.clear();
    g_hurt_own = own_world;
    g_hurt_armed = true;
    g_hurt_loaded = false;
    g_hurt_in_world = false;
    g_hurt_reported = false;
    g_hurt_applied = g_hurt_low = g_hurt_dead = 0;
    g_hurt_until = now() + kHurtReport;
}

// After our reload: each enemy on the list goes down to its share of health in the other games, once our game has its
// character and the co-op scaling of its health is in place here. Health only ever goes down here. Each one waits
// for that as long as the world is kept, as its wounds last in the other games: until a rest (note_rest), our next
// load that starts the world over, or the enemy's death here. Up to 2026-12-04 the list was given up 20 s after our
// reload, an old limit of 1.3.0's (no rule of the game's): an enemy not ready here by then stood whole in our game
// while it was hurt in the others' (xplay24a 1.4: a skeleton 60 m from Remastered's Vamos bonfire, where the guest
// respawned, "1 not found here"). And a list whose enemies were all found at or below their share here, or dead,
// ended with no line at all (xplay24a 1.9 and 2.4).
void hurt_tick() {
    if (g_hurt_until == 0) return;
    if (game::loading() || !game::player()) {
        if (g_hurt_in_world) {
            // A load after our reload that no death or Death Knell kept the world for (arm and keep_for_load begin
            // anew before theirs): a warp, the way home, a lost fight's reload. It starts the world over in our game,
            // the world's dead standing again here too.
            hurt_end("our next load starts the world over");
            return;
        }
        g_hurt_loaded = true;
        g_hurt_until = now() + kHurtReport;
        return;
    }
    if (!g_hurt_loaded) {
        g_hurt_until = now() + kHurtReport;  // still in the old world, at the respawn warp
        // Our game still takes hits until the load begins (0.6 s in the 2026-12-22 test), and the guests count them as
        // taken: our own list follows them.
        static double again = 0;
        if (g_hurt_own && g_armed && !g_own_loaded.empty() && now() - again >= 0.1) {
            again = now();
            std::set<uint32_t> loaded;
            HurtList hurt;
            const std::vector<uint8_t> h = build_hurt(&loaded);
            if (!loaded.empty() && parse_hurt(h.data(), h.size(), &hurt)) {
                merge_hurt(&g_own_hurt, hurt);  // one that left our game meanwhile, or whose share is not settled, keeps its own
                g_own_loaded.insert(loaded.begin(), loaded.end());
                collect_hurt(true);
            }
        }
        return;
    }
    if (!g_hurt_in_world) {
        g_hurt_in_world = true;
        g_hurt_loaded_at = now();
    }
    g_hurt_armed = false;
    if (g_hurt_apply.empty()) {
        hurt_end(nullptr);
        return;
    }
    static double last = 0;
    if (now() - last < 0.25) return;
    last = now();
    // Once, after kHurtReport: the ones still waiting, and why (their wait goes on).
    const bool report = !g_hurt_reported && now() > g_hurt_until;
    static int late_lines = 0;
    for (auto it = g_hurt_apply.begin(); it != g_hurt_apply.end();) {
        const uintptr_t chr = chr_by_net(it->first);
        uintptr_t vt = 0;
        uint32_t hp = 0, max_hp = 0;
        const char* wait = nullptr;
        if (!chr) {
            wait = "no character of ours has that handle (its map block is not loaded here)";
        } else if (!read_ptr(chr, &vt) || vt != va(kEnemyVtable)) {
            wait = "the character of that handle is not an enemy here";
        } else if (!read32(chr + 0x3E8, &hp) || !read32(chr + 0x3EC, &max_hp) || static_cast<int>(max_hp) <= 0) {
            wait = "its health does not read";
        } else if (static_cast<int>(hp) <= 0) {
            ++g_hurt_dead;  // its death ends its wounds
            it = g_hurt_apply.erase(it);
            continue;
        } else if (!world::scale_ready(chr)) {
            wait = "the co-op scaling of its health is not in place here yet";
        }
        if (wait) {
            if (report) {
                char here[48] = "";
                if (max_hp) {
                    std::snprintf(here, sizeof(here), " (HP %d/%d here)", static_cast<int>(hp),
                                  static_cast<int>(max_hp));
                }
                LOG_INFO("[coop] Hurt enemy (net handle %u: map index %u, place %u) still to put back %.0f s after our "
                         "reload: %s%s; its share %d/%d", it->first, (it->first >> 11) & 0x1F, it->first & 0x7FF,
                         now() - g_hurt_loaded_at, wait, here, it->second.hp, it->second.max_hp);
            }
            ++it;
            continue;
        }
        const double share = static_cast<double>(it->second.hp) / it->second.max_hp;
        const int want = std::max(1, static_cast<int>(share * static_cast<int>(max_hp) + 0.5));
        if (want < static_cast<int>(hp)) {
            set_hp(chr, want);
            ++g_hurt_applied;
            static int lines = 0;
            if (g_hurt_reported && ++late_lines <= 40) {
                LOG_INFO("[coop] Hurt enemy (net handle %u) put back %.0f s after our reload: HP %d -> %d of %d",
                         it->first, now() - g_hurt_loaded_at, static_cast<int>(hp), want, static_cast<int>(max_hp));
            } else if (!g_hurt_reported && ++lines <= 60) {
                uint32_t entity = 0;
                read32(chr + 0x2B0, &entity);
                LOG_INFO("[coop] Hurt enemy %d (net handle %u) put back: HP %d -> %d of %d (its share in the lists "
                         "%d/%d)", static_cast<int>(entity), it->first, static_cast<int>(hp), want,
                         static_cast<int>(max_hp), it->second.hp, it->second.max_hp);
            }
        } else {
            ++g_hurt_low;
        }
        it = g_hurt_apply.erase(it);
    }
    if (report) {
        g_hurt_reported = true;
        if (!g_hurt_apply.empty()) {
            LOG_INFO("[coop] Our reload put back the health of %d hurt enemies so far; %u wait until our game has them "
                     "ready (until a rest or a load that starts the world over)", g_hurt_applied,
                     static_cast<unsigned>(g_hurt_apply.size()));
        }
    }
    if (g_hurt_apply.empty()) hurt_end(nullptr);
}

bool parse(const uint8_t* d, size_t size, List* out) {
    out->clear();
    uint32_t w[3];
    if (!d || size < 8) return false;
    std::memcpy(w, d, 8);
    if (w[0] != kMagic || w[1] != kVersion) return false;
    size_t at = 8;
    while (at + 12 <= size) {
        std::memcpy(w, d + at, 12);
        if (w[0] == kEnd) return true;
        const uint32_t bytes = (w[2] + 7) / 8;
        if (w[2] == 0 || w[2] > 0x10000 || w[1] != 12 + bytes || at + w[1] > size) return false;
        Set s;
        s.key = w[0];
        s.n = w[2];
        s.dead.assign(d + at + 12, d + at + w[1]);
        out->push_back(std::move(s));
        at += w[1];
    }
    return false;
}

std::vector<uint8_t> serialize(const List& list) {
    std::vector<uint8_t> out(8);
    const uint32_t head[2] = {kMagic, kVersion};
    std::memcpy(out.data(), head, 8);
    for (const Set& s : list) {
        const uint32_t w[3] = {s.key, static_cast<uint32_t>(12 + s.dead.size()), s.n};
        const size_t at = out.size();
        out.resize(at + 12 + s.dead.size());
        std::memcpy(out.data() + at, w, 12);
        if (!s.dead.empty()) std::memcpy(out.data() + at + 12, s.dead.data(), s.dead.size());
    }
    const uint32_t end[3] = {kEnd, 0, 0};
    const size_t at = out.size();
    out.resize(at + 12);
    std::memcpy(out.data() + at, end, 12);
    return out;
}

int dead_count(const List& list) {
    int n = 0;
    for (const Set& s : list) {
        for (uint8_t b : s.dead) {
            for (; b; b &= b - 1) ++n;
        }
    }
    return n;
}

Set* find(List& list, uint32_t key) {
    for (Set& s : list) {
        if (s.key == key) return &s;
    }
    return nullptr;
}

// Dead in either list is dead.
void merge_dead(List* base, const List& add) {
    for (const Set& a : add) {
        Set* b = find(*base, a.key);
        if (!b) {
            base->push_back(a);
        } else if (b->n == a.n && b->dead.size() == a.dead.size()) {
            for (size_t i = 0; i < a.dead.size(); ++i) b->dead[i] |= a.dead[i];
        }
    }
}

// The sets `base` does not have, from `add`.
void add_missing(List* base, const List& add) {
    for (const Set& a : add) {
        if (!find(*base, a.key)) base->push_back(a);
    }
}

uint32_t call_build(uintptr_t wcm, uint8_t* out) {
    using BuildFn = uint32_t (*)(uintptr_t, uint8_t*);
    __try {
        return reinterpret_cast<BuildFn>(va(kBuildList))(wcm, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// GameMan's copy replaced through the game's own setter: its heap, which the load frees it with.
bool call_set(bool own, const uint8_t* data, uint32_t bytes) {
    using SetFn = void (*)(uint32_t size, const uint8_t* data, uint8_t own);
    __try {
        reinterpret_cast<SetFn>(va(kSetList))(bytes, data, own ? 1 : 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void call_free(bool own) {
    if (!game::game_man()) return;
    using FreeFn = void (*)(uint8_t own);
    __try {
        reinterpret_cast<FreeFn>(va(kFreeList))(own ? 1 : 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The size of GameMan's copy (0: none, or a load took it).
uint32_t game_list_size(bool own) {
    const uintptr_t gm = game::game_man();
    uint32_t size = 0;
    if (!gm || !read32(gm + (own ? kGmOwnList : kGmHostList), &size)) return 0;
    return size;
}

// Gives the game the list our reload is to take: ours merged with the guests' (we host; dead in any game is dead
// there too, a guest's kill during our load included), or the host's (a guest: the host's game decides the HP of
// the characters both games have; ours fills in the sets the host does not have loaded).
bool give(const char* why) {
    List list = g_ours;
    char from[64];
    if (g_armed_own) {
        for (const auto& [id, mate] : g_mates) merge_dead(&list, mate);
        std::snprintf(from, sizeof(from), "ours and %u guest list(s)", static_cast<unsigned>(g_mates.size()));
    } else {
        for (const auto& [id, mate] : g_mates) merge_dead(&list, mate);
        const unsigned mates = static_cast<unsigned>(g_mates.size());
        if (!g_host.empty()) {
            const List others = std::move(list);
            list = g_host;
            add_missing(&list, others);
            std::snprintf(from, sizeof(from), "the host's list, and %u of other guests", mates);
        } else {
            std::snprintf(from, sizeof(from), "our own list and %u of other guests: none came from the host", mates);
        }
    }
    lostfight::take_out(&list, g_lost);
    const std::vector<uint8_t> data = serialize(list);
    const uint32_t size = static_cast<uint32_t>(data.size());
    if (!call_set(g_armed_own, data.data(), size) || game_list_size(g_armed_own) != size) {
        LOG_ERROR("[coop] %s: the list of the world's dead could not be handed to the game", why);
        return false;
    }
    g_given = list;
    LOG_INFO("[coop] %s: our reload keeps %d dead character(s) of this world dead (%s)", why, dead_count(list), from);
    return true;
}

// WorldChrMan's character sets as the list's builder walks them (0x372C20: [+0x180] - 2 of them, 0x18 apart from
// +0x188, the set at +0x198 when +0x188 is not 0; PTDE 0xE3E540: +0xE0, 0xC apart from +0xE4, set at +0xEC). A set's
// key is [[set+8]+8] (0x1400D7630; PTDE [[set+4]+4]), its count +0x48 and its characters [+0x50], 0x38 apart (PTDE
// +0x3C, [+0x40], 0x20 apart). The game's own apply of one set's record is 0x36AEF0(set, header, record) (PTDE
// 0xE44150): it checks key, size and count and kills each marked character through the call that rules.cpp
// hk_dead_list_kill watches, so a late apply follows the same kill rules as the load's.
constexpr uintptr_t kApplySet = 0x36AEF0;
constexpr uintptr_t kSetsCount = 0x180, kSetsFirst = 0x188, kSetsStride = 0x18, kSetPtr = 0x10;
constexpr uintptr_t kSetCount = 0x48, kSetChrs = 0x50, kChrStride = 0x38, kChrHpField = 0x3E8;

uint32_t set_key(uintptr_t set) {
    uintptr_t holder = 0;
    uint32_t key = 0;
    return read_ptr(set + 8, &holder) && holder && read32(holder + 8, &key) ? key : 0;
}

bool call_apply(uintptr_t set, uint8_t* record) {
    using ApplyFn = void (*)(uintptr_t, uint8_t*, uint8_t*);
    __try {
        reinterpret_cast<ApplyFn>(va(kApplySet))(set, record, record);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// A death's reload (or a load that keeps the world) hands the game the list of the world's dead, and the load applies
// it once, to the character sets that are there at that moment, then frees it. The map blocks around the one we load
// into get their characters a moment later (0.6 to 1.4 s in the logs: a death in the Undead Burg with Firelink's
// bonfire, the Burg's set came after the list was gone), and their dead stood up again in our game: a host's
// stayed standing where they spawned and did nothing (no other game's report kills them in the host's game), a
// guest's died again on the host's next report of them (Remastered player's report, 2026-12-12: "all previously
// killed enemies appear standing and static at their spawn point"). A set that comes after our load took the list is
// given its record here, once: only the marked characters that still live, through the game's own apply.
void late_end(const char* why) {
    if (!g_late_started && g_late.empty()) return;
    if (g_late_started && (g_late_sets || why)) {
        LOG_INFO("[coop] Our reload's list of the world's dead, for the sets that came after it: %d set(s), %d "
                 "character(s) put down%s%s", g_late_sets, g_late_kills, why ? "; " : "", why ? why : "");
    }
    g_late.clear();
    g_late_started = false;
    g_late_sets = g_late_kills = 0;
}

void late_tick() {
    if (g_late.empty()) return;
    if (game::loading() || !game::player()) {
        if (g_late_started) late_end("our next load starts over");
        return;
    }
    uintptr_t wcm = 0;
    uint32_t sets = 0;
    if (!read_ptr(va(kWorldChrManVar), &wcm) || !wcm || !read32(wcm + kSetsCount, &sets) || sets < 2 || sets > 64) return;
    const bool first = !g_late_started;
    g_late_started = true;
    for (uint32_t i = 0; i + 2 < sets; ++i) {
        const uintptr_t at = wcm + kSetsFirst + i * kSetsStride;
        uintptr_t used = 0, set = 0;
        uint32_t n = 0;
        if (!read_ptr(at, &used) || !used || !read_ptr(at + kSetPtr, &set) || !set || !read32(set + kSetCount, &n) || !n) {
            continue;
        }
        const uint32_t key = set_key(set);
        auto it = std::find_if(g_late.begin(), g_late.end(), [&](const Set& s) { return s.key == key; });
        if (it == g_late.end()) continue;
        const Set want = *it;
        g_late.erase(it);
        // There at our first frame in the world: the load applied it (the game's own rule; nothing more here).
        if (first || want.n != n || want.dead.size() != (n + 7) / 8) continue;
        uintptr_t chrs = 0;
        if (!read_ptr(set + kSetChrs, &chrs) || !chrs) continue;
        std::vector<uint8_t> record(12 + want.dead.size(), 0);
        const uint32_t head[3] = {key, static_cast<uint32_t>(record.size()), n};
        std::memcpy(record.data(), head, 12);
        int alive = 0;
        for (uint32_t c = 0; c < n; ++c) {
            if (!(want.dead[c / 8] & (1u << (c % 8)))) continue;
            uintptr_t chr = 0;
            uint32_t hp = 0;
            if (!read_ptr(chrs + c * kChrStride, &chr) || !chr || !read32(chr + kChrHpField, &hp) ||
                static_cast<int>(hp) <= 0) {
                continue;
            }
            record[12 + c / 8] |= static_cast<uint8_t>(1u << (c % 8));
            ++alive;
        }
        ++g_late_sets;
        if (!alive) continue;
        if (!call_apply(set, record.data())) {
            LOG_ERROR("[coop] The list of the world's dead could not be applied to set %08X", key);
            continue;
        }
        int still = 0;
        for (uint32_t c = 0; c < n; ++c) {
            if (!(record[12 + c / 8] & (1u << (c % 8)))) continue;
            uintptr_t chr = 0;
            uint32_t hp = 0;
            if (read_ptr(chrs + c * kChrStride, &chr) && chr && read32(chr + kChrHpField, &hp) && static_cast<int>(hp) > 0) {
                ++still;
            }
        }
        g_late_kills += alive - still;
        static int lines = 0;
        if (++lines <= 40) {
            LOG_INFO("[coop] Set %08X came after our reload took the list of the world's dead: %d of its %d dead stood "
                     "again here, %d put down as the load does%s", key, alive, dead_count({want}), alive - still,
                     still ? " (the rest kept alive by the kill rules)" : "");
        }
    }
    if (g_late.empty()) late_end(nullptr);
}

}  // namespace

std::vector<uint8_t> build() {
    uintptr_t wcm = 0;
    if (game::loading() || !game::player() || !read_ptr(va(kWorldChrManVar), &wcm) || !wcm) return {};
    const uint32_t size = call_build(wcm, nullptr);
    if (size < 20 || size > 0x100000) return {};
    std::vector<uint8_t> out(size);
    if (call_build(wcm, out.data()) != size) return {};
    return out;
}

void note_list(uint64_t from, bool from_host, const uint8_t* data, size_t size) {
    List list;
    if (!parse(data, size, &list)) {
        static int lines = 0;
        if (++lines <= 10) LOG_INFO("[coop] A list of the world's dead that does not read (%u bytes)", unsigned(size));
        return;
    }
    // Kept until we stand in the world again (tick): one that comes while we live is gone the same frame.
    const bool first = from_host ? g_host.empty() : !g_mates.count(from);
    if (first && (g_dead || g_armed)) {
        LOG_INFO("[coop] The %s list of the world's dead came (%d dead)", from_host ? "host's" : "guest's",
                 dead_count(list));
    }
    if (from_host) {
        g_host = std::move(list);
    } else {
        g_mates[from] = std::move(list);
    }
    // Kills during our load: a list our reload has not taken yet gets them.
    // At a Death Knell, whose load begins with our own list alone, that is also all that they killed where we were not.
    if (g_armed && !(from_host && g_armed_own) && game_list_size(g_armed_own)) give("A list came during our load");
}

std::vector<uint8_t> build_hurt(std::set<uint32_t>* loaded) {
    std::vector<uint8_t> out;
    uintptr_t wcm = 0, info = 0;
    uint32_t blocks = 0;
    // Remastered: the set count [[WorldChrMan+0x10]+0x18] (PTDE +0xC), the sets at +0x440 + k * 8 (PTDE +0x240 +
    // k * 4).
    if (game::loading() || !game::player() || !read_ptr(va(kWorldChrManVar), &wcm) || !wcm ||
        !read_ptr(wcm + 0x10, &info) || !info || !read32(info + 0x18, &blocks) || blocks > 0x1C) {
        return out;
    }
    std::vector<int32_t> words;
    int left_out = 0;
    for (uint32_t k = 0; k < blocks; ++k) {
        uintptr_t set = 0, entries = 0;
        uint32_t n = 0;
        if (!read_ptr(wcm + 0x440 + k * 8, &set) || !set || !read32(set, &n) || !read_ptr(set + 8, &entries) ||
            n > 0x800) {
            continue;
        }
        for (uint32_t i = 0; i < n; ++i) {
            uintptr_t chr = 0, vt = 0;
            uint32_t net = 0, hp = 0, max_hp = 0;
            if (!read_ptr(entries + i * 0x38, &chr) || !chr || !read_ptr(chr, &vt) || vt != va(kEnemyVtable) ||
                !read32(chr + 0xDC, &net) || static_cast<int>(net) < 0) {
                continue;
            }
            if (loaded) loaded->insert(net);
            if (!read32(chr + 0x3E8, &hp) || !read32(chr + 0x3EC, &max_hp) || static_cast<int>(hp) <= 0 ||
                hp >= max_hp) {
                continue;
            }
            // Not the damage the host is still to be sent (world.cpp, g_unheard): it would take it twice.
            if (const int kept = world::unheard_damage(net); kept > 0) {
                hp += static_cast<uint32_t>(kept);
                if (hp >= max_hp) continue;
            }
            // A share that is not the enemy's (its scaling changing here: world::share_known) is left out: the
            // reload takes the lowest share any list gives, so one such list kept it. A guest's copy of an enemy the
            // host reports holds the host's number for the host's max, and as the host fell the guest's copies of
            // the Bell Gargoyles stood at 1218 of 2967 and 699 of 2967 (the max grown here): the host's reload put the
            // first, whole before its fight, back to 41 % and the second to 24 % (2026-12-12). The host's reload
            // takes no guest's share of an enemy its own game had (collect_hurt).
            if (!world::share_known(chr)) {
                ++left_out;
                continue;
            }
            words.push_back(static_cast<int32_t>(net));
            words.push_back(static_cast<int32_t>(hp));
            words.push_back(static_cast<int32_t>(max_hp));
        }
    }
    static int said_left_out = 0, left_out_lines = 0;
    if (left_out != said_left_out && left_out_lines < 30) {
        ++left_out_lines;
        LOG_INFO("[coop] Our list of hurt enemies: %u, %d left out (their share of health here is not settled)",
                 static_cast<unsigned>(words.size() / 3), left_out);
    }
    said_left_out = left_out;
    const uint32_t head[2] = {kHurtMagic, static_cast<uint32_t>(words.size() / 3)};
    out.resize(8 + words.size() * 4);
    std::memcpy(out.data(), head, 8);
    if (!words.empty()) std::memcpy(out.data() + 8, words.data(), words.size() * 4);
    return out;
}

void note_hurt(uint64_t from, bool from_host, const uint8_t* data, size_t size) {
    HurtList list;
    if (!parse_hurt(data, size, &list)) return;
    // Merged, not replaced: a list holds only the sender's loaded map blocks, and one sent after the sender walked
    // away from an enemy simply leaves it out. That is no heal (only a rest heals, and note_rest clears the lists):
    // the lower share of health wins, and an enemy a later list leaves out keeps what an earlier one said.
    merge_hurt(from_host ? &g_host_hurt : &g_mates_hurt[from], list);
    // Until our load begins the newest lists count (an enemy hurt while we were on our way to the warp).
    if (g_hurt_armed && !g_hurt_loaded && from_host != g_hurt_own) collect_hurt(g_hurt_own);
}

void note_rest() {
    g_lost.clear();
    g_lost_nets.clear();
    g_host.clear();
    g_mates.clear();
    g_host_hurt.clear();
    g_mates_hurt.clear();
    g_own_hurt.clear();
    g_own_loaded.clear();
    hurt_end("a rest starts the world over");
    late_end("a rest starts the world over");
    g_taken = false;
    if (g_dead) g_rested = true;
    if (!g_armed) return;
    g_armed = false;
    if (game_list_size(g_armed_own)) call_free(g_armed_own);
    LOG_INFO("[coop] A rest during our load: our reload starts the world over too");
}

// Our death's reload: the boss fight that nobody else is near is over with it, and its characters start over (lostfight.h).
static void note_lost_fight() {
    g_lost.clear();
    g_lost_nets.clear();
    if (!spectate::lost_alone() && !npcfight::lost_with_us()) return;
    const std::set<uintptr_t> whole = rules::fight_characters();
    uintptr_t wcm = 0;
    uint32_t sets = 0;
    if (whole.empty() || !read_ptr(va(kWorldChrManVar), &wcm) || !wcm || !read32(wcm + kSetsCount, &sets) || sets < 2 || sets > 64) return;
    int dead = 0, hurt = 0;
    for (uint32_t i = 0; i + 2 < sets; ++i) {
        const uintptr_t at = wcm + kSetsFirst + i * kSetsStride;
        uintptr_t used = 0, set = 0, chrs = 0;
        uint32_t n = 0;
        if (!read_ptr(at, &used) || !used || !read_ptr(at + kSetPtr, &set) || !set || !read32(set + kSetCount, &n) || !n ||
            n > 0x10000 || !read_ptr(set + kSetChrs, &chrs) || !chrs) {
            continue;
        }
        Set lost;
        lost.key = set_key(set);
        lost.n = n;
        lost.dead.assign((n + 7) / 8, 0);
        bool any = false;
        for (uint32_t c = 0; c < n; ++c) {
            uintptr_t chr = 0;
            if (!read_ptr(chrs + c * kChrStride, &chr) || !chr || !whole.count(chr)) continue;
            lost.dead[c / 8] |= static_cast<uint8_t>(1u << (c % 8));
            any = true;
            uint32_t hp = 0, max_hp = 0;
            if (!read32(chr + 0x3E8, &hp) || !read32(chr + 0x3EC, &max_hp)) continue;
            if (static_cast<int>(hp) <= 0) ++dead;
            else if (hp < max_hp) ++hurt;
        }
        if (any) g_lost.push_back(std::move(lost));
    }
    for (uintptr_t chr : whole) {
        uint32_t net = 0;
        if (read32(chr + 0xdc, &net) && static_cast<int>(net) >= 0) g_lost_nets.insert(net);
    }
    LOG_INFO("[coop] Our boss fight is lost with our death (nobody else is near it): it starts over, its %u characters whole again "
             "(%d dead, %d hurt)", static_cast<unsigned>(whole.size()), dead, hurt);
}

bool arm(bool own_world) {
    if (g_rested) {
        LOG_INFO("[coop] A rest came during our death: our reload starts the world over, as everyone's did");
        return false;
    }
    const std::vector<uint8_t> raw = build();
    if (!parse(raw.data(), raw.size(), &g_ours)) {
        LOG_INFO("[coop] Our world's dead characters could not be read: our reload starts the world over");
        return false;
    }
    late_end("a new load keeps the world");
    note_lost_fight();
    g_armed_own = own_world;
    g_loading_seen = false;
    g_armed = give("Our death's respawn warp goes");
    if (g_armed) {
        hurt_begin(own_world);
        g_own_hurt.clear();
        g_own_loaded.clear();
        if (own_world) {
            const std::vector<uint8_t> h = build_hurt(&g_own_loaded);
            parse_hurt(h.data(), h.size(), &g_own_hurt);
        }
        collect_hurt(own_world);
        if (own_world) {
            LOG_INFO("[coop] Our reload is to put back the health of %u hurt enemies (our own list for the %u enemies "
                     "our game had, the guests' for the others)",
                     static_cast<unsigned>(g_hurt_apply.size()), static_cast<unsigned>(g_own_loaded.size()));
        } else {
            LOG_INFO("[coop] Our reload is to put back the health of %u hurt enemies (the host's list)",
                     static_cast<unsigned>(g_hurt_apply.size()));
        }
    }
    return g_armed;
}

bool keep_for_load(bool own_world, const char* why) {
    if (g_armed) return true;  // a death's reload has its list already
    const std::vector<uint8_t> raw = build();
    List list;
    if (!parse(raw.data(), raw.size(), &list)) {
        LOG_INFO("[coop] %s: our world's dead characters could not be read: the load starts the world over", why);
        return false;
    }
    const uint32_t size = static_cast<uint32_t>(raw.size());
    if (!call_set(own_world, raw.data(), size) || game_list_size(own_world) != size) {
        LOG_ERROR("[coop] %s: the list of the world's dead could not be handed to the game", why);
        return false;
    }
    g_lost.clear();
    g_lost_nets.clear();
    g_ours = std::move(list);
    g_given = g_ours;
    late_end("a new load keeps the world");
    g_armed = true;
    g_armed_own = own_world;
    g_loading_seen = false;
    LOG_INFO("[coop] %s: our load keeps %d dead character(s) of this world dead (our own list, the %s copy)", why,
             dead_count(g_ours), own_world ? "own world's" : "host's");
    if (!g_host.empty() || !g_mates.empty()) give("The others' lists from before the load");
    HurtList hurt;
    std::set<uint32_t> loaded;
    const std::vector<uint8_t> h = build_hurt(&loaded);
    parse_hurt(h.data(), h.size(), &hurt);
    if (own_world) {  // hurt_tick keeps it up to date until the load begins, an empty one too
        hurt_begin(true);
        g_own_hurt = std::move(hurt);
        g_own_loaded = std::move(loaded);
        collect_hurt(true);
    } else if (!hurt.empty() || (g_hurt_until != 0 && !g_hurt_apply.empty())) {
        hurt_begin(false);
        g_hurt_apply = std::move(hurt);
        merge_hurt(&g_hurt_apply, g_hurt_left);
    }
    if (!g_hurt_apply.empty()) {
        LOG_INFO("[coop] %s: our load is to put back the health of %u hurt enemies (our own)", why,
                 static_cast<unsigned>(g_hurt_apply.size()));
    }
    return true;
}

bool keeps_world() { return g_armed; }

bool hurt_waits(uint32_t handle) { return g_hurt_until != 0 && g_hurt_apply.count(handle) != 0; }

bool listed_dead(uintptr_t chr) {
    if (!g_taken || !chr || g_given.empty()) return false;
    uintptr_t wcm = 0;
    uint32_t sets = 0;
    if (!read_ptr(va(kWorldChrManVar), &wcm) || !wcm || !read32(wcm + kSetsCount, &sets) || sets < 2 || sets > 64) return false;
    for (uint32_t i = 0; i + 2 < sets; ++i) {
        const uintptr_t at = wcm + kSetsFirst + i * kSetsStride;
        uintptr_t used = 0, set = 0, chrs = 0;
        uint32_t n = 0;
        if (!read_ptr(at, &used) || !used || !read_ptr(at + kSetPtr, &set) || !set || !read32(set + kSetCount, &n) || !n ||
            n > 0x10000 || !read_ptr(set + kSetChrs, &chrs) || !chrs) {
            continue;
        }
        for (uint32_t c = 0; c < n; ++c) {
            uintptr_t here = 0;
            if (!read_ptr(chrs + c * kChrStride, &here) || here != chr) continue;
            const uint32_t key = set_key(set);
            for (const Set& s : g_given) {
                if (s.key == key && s.n == n && c / 8 < s.dead.size()) return (s.dead[c / 8] >> (c % 8)) & 1;
            }
            return false;
        }
    }
    return false;
}

void tick() {
    const uintptr_t me = game::player();
    uint32_t hp = 0;
    const bool dead = me && read32(me + 0x3E8, &hp) && static_cast<int>(hp) <= 0;  // PTDE +0x2D4
    if (me && !dead && !game::loading()) {
        // We stand in the world again.
        g_dead = false;
        g_rested = false;
        // (From the ring of the Death Knell on they are kept: the others send them for its load.)
        if (!knell::under_way() && !(g_armed && !g_loading_seen)) {
            g_host.clear();
            g_mates.clear();
        }
        if (!g_hurt_armed) {
            g_host_hurt.clear();
            g_mates_hurt.clear();
        }
    } else if (dead) {
        g_dead = true;
    }
    hurt_tick();
    late_tick();
    // A later load that no death or Death Knell kept the world for starts the world over: nothing is listed dead.
    static bool was_loading = false;
    const bool loading = game::loading();
    if (loading && !was_loading && !g_armed) g_taken = false;
    was_loading = loading;
    if (!g_armed) return;
    if (game::loading()) g_loading_seen = true;
    if (!game_list_size(g_armed_own)) {
        g_armed = false;
        g_late = g_given;
        g_taken = true;
        g_late_started = false;
        g_late_sets = g_late_kills = 0;
        LOG_INFO("[coop] Our reload took the list of the world's dead");
    } else if (g_loading_seen && me && !game::loading()) {
        g_armed = false;
        call_free(g_armed_own);
        LOG_INFO("[coop] Our load did not take the list of the world's dead: dropped");
    }
}

}  // namespace coop::deadlist
