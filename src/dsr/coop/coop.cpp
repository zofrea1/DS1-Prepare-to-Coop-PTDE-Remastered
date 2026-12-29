// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "coop.h"
#include "lang.h"

#include "achievements.h"

#if __has_include("ptc_build.h")
#include "ptc_build.h"  // build.bat: the commit this build is made from
#endif
#ifndef PTC_COMMIT
#define PTC_COMMIT "unknown"
#endif

#include "crterror.h"
#include "startlog.h"
#include "deathtext.h"
#include "drops.h"
#include "firststart.h"
#include "game.h"
#include "handout.h"
#include "hook.h"
#include "items.h"
#include "indict.h"
#include "jolly.h"
#include "npcfight.h"
#include "parries.h"
#include "ride.h"
#include "knell.h"
#include "log.h"
#include "motion.h"
#include "netrate.h"
#include "netsafe.h"
#include "players.h"
#include "rules.h"
#include "session.h"
#include "freeplay.h"
#include "spectate.h"
#include "steam.h"
#include "stress.h"
#include "itemshare.h"
#include "summons.h"
#include "talk.h"
#include "text.h"
#include "updates.h"
#include "activity.h"
#include "friends.h"
#include "settingspage.h"
#include "vanillamp.h"
#include "visible.h"
#include "../../shared/levelcap.h"
#include "farenemies.h"
#include "modelwait.h"
#include "floors.h"
#include "world.h"
#include "netlog.h"
#include "vagrants.h"
#include "aimsync.h"
#include "bells.h"
#include "../title.h"  // title_install_early (the menu textures and the title movie)
#include "overlay.h"

#include "footik.h"  // the Remastered FPS Unlock's (fps-unlock/src/dsr/footik.h): FootIkPlayers
#include "fpsu_buildcfg.h"  // FPSU_DIAGNOSTICS: the hidden test key TestRefusal
#include "settingsmenu.h"
#include "v100.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <random>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>

extern const LangBlob kCoopLang[];  // coop_lang_data.cpp

namespace {

CoopConfig g_cfg;
bool g_enabled = false;
bool g_installed = false;
bool g_items = false;
bool g_steam_hooked = false;

// 2.9.0: a Steam emulator (support reports: "Steam ready: app 211420, user ... (gse orca)" with 480 asked). Its
// steam_api.dll answers the game's Steam calls itself and cannot connect to Steam's Spacewar (app 480), where Prepare
// to Co-op's lobbies and P2P are, so no other player is ever found, while the co-op looked as it always does. Once
// Steam is ready (steam_check), the official client is looked for: Steam's steamclient64.dll, loaded from the Steam
// folder the registry names (HKCU\Software\Valve\Steam SteamPath; with no SteamPath, the path steam_api loads it from,
// ActiveProcess SteamClientDll64). Proton (the Deck) counts as official: its prefix has the Steam folder, those keys
// and steamclient there. No such module: the player is told once (the overlay's notice, the update check's kind) and
// the log says so. The official client answering as another app than the one asked for is only logged. Nothing is
// turned off: the co-op runs and tries as always, in any environment (PTDE's older versions included). The log line has
// the evidence. Diagnostics: RemoteControl `fakeemu 1|0` makes the check see no official client (coop_fake_emu).
#pragma comment(lib, "advapi32.lib")  // RegGetValueW
constexpr const wchar_t* kClientDll = L"steamclient64.dll";
constexpr const wchar_t* kClientValue = L"SteamClientDll64";  // a registry value's name: not text
std::atomic<int> g_fake_emu{-1};  // fakeemu: -1 not used, 1 no official client, 0 the check as it is
int g_emu_checked = -2;           // the g_fake_emu the last check ran with (-2: none ran)
bool g_emu_told = false;          // the notice was shown (once a run)
bool g_emu_notice = false;        // it is on screen
bool g_emu_notice_in_game = false;
ULONGLONG g_emu_notice_at = 0;
std::string g_save_report;

// ---------------------------------------------------------------- the co-op save file
// PTDE: the save manager's constructor (0x733E00) names the file DRAKS0005 + ".sl2": `push 4 ; push L".sl2"` at
// 0x733FC0 (the extension and its length). Co-op characters use their own extension instead.
// Remastered (SaveLoad2): 0x196540 makes the save's SLContentFormat (constructor 0x10BF4E0, which sets the extension
// L".sl2", length 4, in its wide string at +0xD8 through the string's assign 0x10C0C70) and then gives it the prefix
// DRAKS (0x10C01E0). A mid-hook right before the prefix (0x1965AF, rax = the format) assigns our extension in its
// place through the same assign, after checking the string still holds ".sl2". The game's other SLContentFormat
// (0x10CD123) keeps its own.
constexpr uintptr_t kSaveFormatSite = 0x1965AF;
// lea rdx,[L"DRAKS"] ; mov rcx,rax ; call 0x10C01E0
const uint8_t kSaveFormatExpect[] = {0x48, 0x8D, 0x15, 0x12, 0x54, 0x14, 0x01, 0x48, 0x8B, 0xC8, 0xE8, 0x22, 0x9C, 0xF2, 0x00};
constexpr uintptr_t kWideAssign = 0x10C0C70;  // (wstring*, const wchar_t*, length)
constexpr uintptr_t kFormatExtension = 0xD8;  // the wide string: +8 text (or its pointer), +0x18 length, +0x20 capacity
wchar_t g_ext[20] = {};
size_t g_ext_len = 0;
std::string g_ext_name;

void on_save_format(coop::Regs& r) {
    const uintptr_t str = r.rax + kFormatExtension;
    uint64_t len = 0, cap = 0;
    wchar_t now[4] = {};
    if (!coop::read(str + 0x18, &len) || !coop::read(str + 0x20, &cap) || len != 4 || cap >= 8 ||
        !coop::read(str + 8, now, sizeof(now)) || std::wmemcmp(now, L".sl2", 4) != 0) {
        coop::startlog::error("[coop] Save file: the save's name is not the expected one here; DRAKS0005.sl2 is used");
        return;
    }
    reinterpret_cast<void* (*)(uintptr_t, const wchar_t*, size_t)>(coop::image() + kWideAssign)(str, g_ext, g_ext_len);
    coop::startlog::info("[coop] Save file: the game's save is DRAKS0005.%s now", g_ext_name.c_str());
}

// True: the co-op has a save file of its own.
bool patch_save_extension(const char* ext) {
    if (!ext[0] || _stricmp(ext, "sl2") == 0) {
        g_save_report = "Save file: DRAKS0005.sl2 (shared with vanilla play; SaveFileExtension = sl2).";
        return false;
    }
    swprintf_s(g_ext, L".%hs", ext);
    g_ext_len = wcslen(g_ext);
    g_ext_name = ext;
    if (coop::mid_hook(kSaveFormatSite, kSaveFormatExpect, sizeof(kSaveFormatExpect), &on_save_format)) {
        g_save_report = std::string("Save file: DRAKS0005.") + ext + " (co-op characters are kept apart from DRAKS0005.sl2).";
        return true;
    }
    g_save_report = std::string("Save file: the save name code does not match this build (") + coop::last_error() +
                    "); using DRAKS0005.sl2.";
    return false;
}

// ---------------------------------------------------------------- items
// Areas where the session items are refused, by map id (area << 24 | block << 16). Kept for later; off for now,
// so the items work anywhere the player carries them (the game's own animation and state rules still apply).
constexpr bool kAreaRulesOn = false;
struct AreaRule {
    int map;
    int32_t item;  // 0 = every session item
};
const AreaRule kAreaRules[] = {
    {0x12010000, coop::items::kInvade},  // e.g. no invading from the Undead Asylum
};

// "Who can join" is Friends only (below, the settings page): the Pilgrim's Lantern joins a friend's world.
std::atomic<bool> g_friends_only{false};

bool area_allows(int32_t id) {
    if (!kAreaRulesOn) return true;
    const int map = coop::game::map_id() & 0xFFFF0000;
    for (const AreaRule& r : kAreaRules) {
        if (r.map == map && (r.item == 0 || r.item == id)) return false;
    }
    return true;
}

// Remastered Seamless Co-op's rules for when an item can be used (it replaces the game's check for these ids).
int can_use(int32_t id) {
    using namespace coop;
    const bool in_session = session::in_session();
    const bool host = session::hosting();
    const bool invader = session::invader();
    const bool invader_present = rules::state().invader_present;
    // Free play (3.1.0, docs/FREE-PLAY.md): a player in free play, in the free play world or between two worlds.
    // The Vesper Crystal is the way out at any time (to the title screen; no wait for an invader, the world goes on
    // without its host). The Ominous Tome is the player's own duel switch in the world. The world's rules are fixed:
    // no Dried Fingers (always in effect), no Cursed Pendant, and no invasion or covenant duty from there. The bells
    // that find the next world, the Homeward Bone and the Darksign answer below as in any session; session.cpp
    // makes each of them the player's own there.
    if (session::free_member()) {
        switch (id) {
            case items::kLeave: return 1;
            case items::kRules: return session::free_world() && in_session && area_allows(id) ? 1 : 0;
            case items::kTaunt:
            case items::kInfection:
            case items::kInvade:
            case 109:  // the Eye of Death: its curse and its price (a world that must stay open) outlast the session
                return 0;
            case 102: case 111: case 113: case 114:  // the covenants' orbs, when they work through the mod
                if (g_cfg.covenant_items) return 0;
                break;
            default:
                break;
        }
    }
    switch (id) {
        case items::kInvade:  // 1.6.0: also while hosting, with no invader in the world (the party invades together)
            return (!in_session || session::group_invade_open()) && area_allows(id) ? 1 : 0;
        // The Red Eye Orb, the Cracked Red Eye Orb and the Dragon Eye invade as the Baleful Eye Orb does (CovenantItems,
        // 2.8.0), so while hosting with no invader in the world they start the group invasion as it does (use_item).
        // As on PTDE (coop.cpp): the game's rule without its multiplayer test (answer 4, which also drops the offline
        // bit as 3 does), so the covenant, the forms, the play region and floor still hold; in a session otherwise not
        // usable, as the Baleful Eye Orb. The game's rule let the Dragon Eye through to a host alone (xplay21f); its
        // multiplayer test holds these with another player or an NPC summon in the session. Out of one: answer 3 (D64).
        case 102: case 111: case 114:
            if (g_cfg.covenant_items && in_session) return session::group_invade_open() && area_allows(id) ? 4 : 0;
            return 3;
        case items::kHost:
        case items::kJoin:
            return !in_session && area_allows(id) ? 1 : 0;
        case items::kLeave:  // 2.8.0: a guest or an invader at any time; the host disbands once no invader is in the
                             // world, or one has been for kHostLeaveWait (3 minutes): up to then the item was refused
                             // to everyone but invaders while one was in the world
            if (!in_session) return 0;
            if (!host) return 1;
            return !invader_present || session::invader_present_for() >= session::kHostLeaveWait ? 1 : 0;
        case items::kRules:
        case items::kTaunt:
            return host && area_allows(id) ? 1 : 0;
        case items::kInfection:  // our own world, with or without a session, but not while joining another
            return (host || !session::active()) && game::own_world() && area_allows(id) ? 1 : 0;
        case items::kBlossom:
        case items::kBloody:
        case items::kParchment:  // retired in 1.8.0 (items.cpp, retired_tick)
            return 0;
        case items::kKnell:  // in a session, standing, out of a boss fight, with a teammate (an invader: a target) standing
            return knell::can_use() ? 1 : 0;
        case items::kVigil:  // a co-op player in a session: our summon sign, for the others' Death Knells (1.5.0)
            return in_session && !invader && session::sign_refusal() == nullptr ? 1 : 0;
        case 230:  // Elizabeth's Mushroom
        case 240:  // Divine Blessing
        case 390: case 391: case 392: case 393: case 394: case 395: case 396:  // Fire Keeper Souls
        case 500:  // Humanity
        case 501:  // Twin Humanities
            if (!in_session) return -1;
            return !invader && !invader_present ? 1 : 0;
        // Estus Flask (full, levels 0-7): the game forbids it to black phantoms (EquipParamGoods enable_black 0; its
        // heal lands on them, effectTargetGhost). An invader in the host's world may drink, with the charges capped
        // for the invasion (session.cpp, kInvaderEstus). Not in ds1sc.
        // A blade of the Darkmoon (2.8.0) arrives as a white phantom, whom the game's rule would forbid it too: it
        // drinks as the guest it was before.
        case 201: case 203: case 205: case 207: case 209: case 211: case 213: case 215:
            return (invader || session::protecting()) && !coop::game::own_world() ? 1 : -1;
        case 330:  // Homeward Bone: the host or a co-op guest, and it takes everyone to the host's last bonfire; not
                   // while an invader is here, a teammate is down or a reload is pending, but in a boss fight it is
                   // the way out, as in single player. Every co-op player needs a bone (session::homeward says who
                   // has none; the host checks a guest's again).
            if (!in_session) return -1;
            return session::homeward_open() && session::bone_hold() == session::kHoldNone ? 1 : 0;
        case 117:  // Darksign: the Homeward Bone's trip at the cost of every soul and all humanity (SpEffect 3226),
                   // for everyone; the way out of a boss fight or an invasion too (invaders are sent home)
            if (!in_session) return -1;
            return session::homeward_open() && !session::darksign_held() ? 1 : 0;
        case 115:  // Black Eye Orb: in a session the fight comes to the shared world (npcfight.h), for the host and for a
                   // co-op guest who holds one, where the game's own rule allows it; why not is said on use
            if (!in_session) return -1;
            if (!session::free_world()) return invader || session::protecting() ? 0 : 4;
            return host && !invader_present ? 2 : 0;
        case 116:  // the Painted World's, which the finished game does not hand out
            if (!in_session) return -1;
            return host && !invader_present ? 2 : 0;
        // D64: the game runs offline, and its rule refuses these rows' disable_offline items there (items.cpp), while
        // PTDE's online game lets them be used. Each has its use here (use_item): the Eye of Death our Gravelording;
        // the White and Red Sign Soapstones the note that vanilla summons are off; the Red Eye Orb, the Cracked Red Eye
        // Orb, the Blue Eye Orb and the Dragon Eye CovenantItems' invasion and blade, or the note that vanilla
        // invasions are off. They take the game's rule as on PTDE, without the offline bit.
        // The Orange Guidance Soapstone writes a message, which Prepare to Co-op carries to the games we are linked
        // with (pulldb.cpp; the write's own online test is off there too).
        // The Red Eye Orbs and the Dragon Eye in a session: above, as the Baleful Eye Orb.
        case 109:
        case 100: case 101:
        case 113:
        case 106:
            return 3;
        default:
            return -1;
    }
}

bool use_item(int32_t id) {
    using namespace coop;
    if (knell::swallow_use(id)) return true;
    // The game's own summoning and invading are off (vanillamp.cpp): the soapstone or orb answers with a note and
    // keeps its effect (and a Cracked Red Eye Orb is not used up: the game's UseGoods, which takes it, is not run).
    // 2.8.0 (CovenantItems): the covenants' own orbs work through the mod. The Red Eye Orb, the Cracked Red Eye Orb
    // and the Dragon Eye invade as the Baleful Eye Orb does (and none is used up: the game's UseGoods is not run); the
    // Blue Eye Orb answers a world under invasion as a blade of the Darkmoon.
    if (g_cfg.covenant_items && (id == 102 || id == 111 || id == 114 || id == 113)) {
        if (id == 113) {
            // Alone in our own world, closed or open with nobody in it (2.8.0).
            if (session::in_session() && !session::alone_in_open_world()) {
                text::show(TR(L"The Blue Eye Orb answers a world under invasion: not while others are in your world or "
                           L"you are in another's"));
            } else {
                session::protect();
            }
        } else if (session::in_session() && !session::group_invade_open()) {
            text::show(TR(L"Not while in a session"));
        } else if (id == 114) {
            session::invade_dragon();  // the Dragon Eye: a Dragon Spirit, drawn dark (session.cpp own_look)
        } else {
            session::invade();
        }
        return true;
    }
    if (const wchar_t* note = vanillamp::item_note(id)) {
        LOG_INFO("[coop] Vanilla multiplayer item %d used: refused (the co-op items take its place)", id);
        text::show(note);
        return true;
    }
    switch (id) {
        // 3.1.0: with no Password and FreePlay on, the bell and the lantern are free play's (session::free_entry).
        case items::kHost:
            if (!session::free_entry()) session::host();
            return true;
        case items::kJoin:
            if (session::free_entry()) return true;
            // An invitation first; then, with a password, a world of that password and after it a friend's world
            // (session::join), with none a friend's world.
            if (friends::join_invited()) return true;
            if (g_friends_only) {
                friends::join_best();
            } else {
                session::join();
            }
            return true;
        case items::kInvade: session::invade(); return true;
        case items::kLeave: session::leave(); return true;
        case items::kRules: session::cycle_rules(); return true;
        case items::kTaunt: session::taunt(); return true;
        case items::kInfection: session::curse_world(); return true;
        case items::kKnell: knell::use(); return true;
        case items::kVigil: {
            // The soapstone's animation and effect play, and our summon sign goes where we stand (session.cpp), free.
            if (!session::in_session()) return true;
            const char* why = session::place_summon_sign();
            text::show(why ? text::widen(why)
                           : std::wstring(tr(L"Summon sign placed: the others' Death Knell can bring them here")));
            return true;
        }
        case 109:
            // The Eye of Death (2.8.0): in a session it curses the session's world for everyone, for the host's
            // ten minutes; out of one, up to three other worlds, ten minutes each (session.cpp).
            return session::gravelord_curse();
        case npcfight::kOrb:
            // Out of a session the game's own way goes on: a world of Lautrec's own (free play: as before).
            if (!session::in_session() || session::free_world()) return false;
            if (!npcfight::use_orb()) LOG_INFO("[coop] Black Eye Orb: not now, we are on our way");
            return true;
        case 330:
            // In a session the bone takes everyone to the host's last bonfire (session tick), whoever used it.
            if (!session::in_session()) return false;
            session::homeward(session::kHomeBone);
            return true;
        case 117:
            // The Darksign's effect (SpEffect 3226) is the Homeward Bone's (3220, stateInfo 16) plus clearSoul and
            // heroPointDamage 99: the same trip for everyone, and the user loses every soul and all humanity, with
            // no bloodstain, as in the game (taken when the trip goes).
            if (!session::in_session()) return false;
            session::homeward(session::kHomeDarksign);
            return true;
        default:
            return false;
    }
}

// The Crimson Blossoms we hold. In another player's world the key items sit in a key array of that world, which
// every load there empties (session.cpp, g_keys_gained), and a death's Blossom is given at its respawn warp, a moment
// before that load: a guest's Blossoms were gone when they stood again, and their debuff never came (2026-10-28,
// three deaths). The count is kept here and put back after such a load (blossom_keep_tick).
int g_blossoms_kept = 0;

int blossom_count() { return std::max(coop::items::count(coop::items::kBlossom), g_blossoms_kept); }
void wither_blossoms() {
    g_blossoms_kept = 0;
    coop::items::remove_all(coop::items::kBlossom);
}
bool give_blossom() {
    const int before = coop::items::count(coop::items::kBlossom);
    const int held = std::max(before, g_blossoms_kept);
    if (held >= 5) return false;
    coop::items::give(coop::items::kBlossom, 1);
    if (coop::items::count(coop::items::kBlossom) <= before) return false;
    g_blossoms_kept = held + 1;
    coop::items::announce(coop::items::kGoodsCategory, coop::items::kBlossom, 1);
    return true;
}

// The Bloody Marys in the inventory follow the session's count (world::bloody(), the host's): one more for everyone
// with each death, all gone with a rest, a team wipe or the session's end. A load in another player's world empties
// that world's key array; the count is put back, without a new notice.
int g_bloody_told = 0;  // the count last announced
void bloody_items_tick() {
    static ULONGLONG last = 0;
    if (GetTickCount64() - last < 500) return;
    last = GetTickCount64();
    using namespace coop;
    if (!session::active()) world::set_bloody(0);
    if (!game::player() || game::loading()) return;
    const int want = world::bloody();
    int have = items::count(items::kBloody);
    if (have != want) {
        if (have > want) {
            items::remove_all(items::kBloody);
            have = 0;
        }
        if (want > have) items::give(items::kBloody, want - have);
        LOG_INFO("[coop] Bloody Marys in the inventory: %d -> %d", have, items::count(items::kBloody));
    }
    if (want > g_bloody_told) items::announce(items::kGoodsCategory, items::kBloody, want - g_bloody_told);
    g_bloody_told = want;
}

void blossom_keep_tick() {
    using namespace coop;
    static ULONGLONG last = 0;
    if (g_blossoms_kept <= 0 || GetTickCount64() - last < 1000) return;
    last = GetTickCount64();
    if (!session::in_session() || game::own_world() || !game::in_game() || game::loading() || !game::player()) return;
    const int have = items::count(items::kBlossom);
    if (have >= g_blossoms_kept) return;
    if (items::give(items::kBlossom, g_blossoms_kept - have)) {
        LOG_INFO("[coop] Crimson Blossoms back in the inventory after the load in another player's world (%d -> %d)",
                 have, g_blossoms_kept);
    }
}

// ---------------------------------------------------------------- the Homeward miracle
// Homeward (Magic 5210) puts on effect 580, which turns into 581 after 0.6 s: stateInfo 16, the return to the last
// bonfire, as the Homeward Bone's 3220. The game marks it unusable in multiplayer (enable_multi off). In a session the
// host or a co-op guest may cast it whenever the Homeward Bone could be used (session::bone_hold, and no trip of the
// party's started a moment ago), and it takes everyone to the host's last bonfire as the bone does, with no bone from
// anyone. The cast spends a use, so it is closed beforehand rather than refused afterwards (a guest's can still be
// refused by the host's game, which knows more).
constexpr int32_t kHomewardMiracle = 5210;
bool g_miracle = false;  // the return-to-bonfire call is hooked (world::set_homeward_state_handler)

void homeward_miracle_tick() {
    using namespace coop;
    const bool allow = g_miracle && session::homeward_open() && session::bone_hold() == session::kHoldNone &&
                       !session::trip_slot_busy();
    static int shown = -1;
    if (static_cast<int>(allow) != shown && items::set_magic_multi(kHomewardMiracle, allow)) shown = allow ? 1 : 0;
}

// The return-to-bonfire state on our character. In a session only the Homeward miracle gets here: the bone's and the
// Darksign's effects are never put on there (use_item). The host's or a co-op guest's takes everyone to the host's
// bonfire; anyone else's (an invader's) is dropped (the session stays). The state is on for a few frames: the first
// frame of each effect asks for the trip, the frames after it in the same effect do not (a second ask would be
// refused, the trip being queued). A gap of half a second ends an effect: two casts are seconds apart, and a frame
// hitch inside one is shorter.
bool homeward_state() {
    using namespace coop;
    if (!session::in_session()) return false;
    static ULONGLONG last = 0;
    const ULONGLONG t = GetTickCount64();
    const bool fresh = t - last > 500;
    last = t;
    if (fresh) {
        if (session::homeward_open()) {
            LOG_INFO("[coop] The Homeward miracle: the party's trip home");
            session::homeward(session::kHomeMiracle);
        } else {
            LOG_INFO("[coop] A return to the bonfire in a session that cannot take the party's trip: dropped");
        }
    }
    return true;
}

// A bonfire rest: the co-op items the player lacks, the Crimson Blossoms wither, and the host remembers where
// guests arrive.
void before_rest() {
    if (g_items) {
        coop::items::grant_missing();
        wither_blossoms();
        coop::world::clear_death_debuff();
    }
    coop::session::remember_rest_point();
}

// ---------------------------------------------------------------- per frame
bool game_has_focus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void hotkeys() {
    static bool down[4] = {};
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const int keys[4] = {VK_F1, VK_F2, VK_F3, VK_F4};
    static const char* const kNames[4] = {"host", "join", "leave", "invade"};
    for (int i = 0; i < 4; ++i) {
        const bool pressed = ctrl && (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
        if (pressed && !down[i]) {
            const bool focus = game_has_focus();
            LOG_INFO("[coop] Ctrl+F%d (%s)%s", i + 1, kNames[i], focus ? "" : " ignored: the game window is not in front");
            if (focus) {
                switch (i) {
                    case 0:
                        if (!coop::session::free_entry()) coop::session::host();
                        break;
                    case 1:
                        if (coop::session::free_entry()) break;
                        if (coop::friends::join_invited()) break;
                        if (g_friends_only) {
                            coop::friends::join_best();
                        } else {
                            coop::session::join();
                        }
                        break;
                    case 2: coop::session::leave(); break;
                    case 3: coop::session::invade(); break;
                }
            }
        }
        down[i] = pressed;
    }
}

// Right after the game's SteamAPI_RunCallbacks, on the game thread.
void tick_body() {
    coop::session::tick();
    coop::world::tick();
    coop::talk::tick();
    coop::drops::tick();
    coop::deathtext::tick();
    coop::spectate::tick();
    coop::visible::tick();
    coop::farenemies::tick();
    if (g_items) coop::knell::tick();
    coop::netrate::tick(coop::session::net_rate());
    coop::session::show_block_tick();
    coop::players::tick();
    coop::stress::tick();
    coop::netlog::tick();
    coop::vagrants::tick();
    coop::achievements::tick(g_cfg.steam_achievements);
    coop::bells::tick();
    coop::updates::tick();
    coop::activity::tick();
    coop::friends::tick();
    if (g_items) {
        coop::items::tick();
        homeward_miracle_tick();
        blossom_keep_tick();
        bloody_items_tick();
    }
    if (g_cfg.hotkeys) hotkeys();
    static ULONGLONG last_beat = 0;
    if (GetTickCount64() - last_beat > 60000) {
        last_beat = GetTickCount64();
        LOG_INFO("[coop] Tick running (session %s)", coop::session::active() ? "active" : "idle");
    }
}

// ---------------------------------------------------------------- the Steam check (above)
// A path as compared: full, long form, '\' separators, lower case, no separator at the end.
std::wstring steam_check_path(std::wstring p) {
    if (p.empty()) return p;
    for (wchar_t& c : p) c = c == L'/' ? L'\\' : c;
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 2, buf, nullptr);
    if (n > 0 && n < MAX_PATH * 2) p = buf;
    n = GetLongPathNameW(p.c_str(), buf, MAX_PATH * 2);
    if (n > 0 && n < MAX_PATH * 2) p = buf;
    for (wchar_t& c : p) c = static_cast<wchar_t>(std::towlower(c));
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    return p;
}

std::wstring steam_check_reg(const wchar_t* key, const wchar_t* value) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return L"";
    return buf;
}

std::string steam_check_text(const std::wstring& w) {
    if (w.empty()) return "none";
    char out[MAX_PATH * 3] = {};
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out, sizeof(out), nullptr, nullptr);
    return out;
}

// Each tick: once Steam is ready (and again after `fakeemu`), the check and its log line; the notice's time.
void steam_check() {
    if (g_emu_notice) {
        const bool gone = g_emu_notice_in_game ? GetTickCount64() - g_emu_notice_at > 20000 : coop::game::in_game();
        if (gone) {
            coop::overlay::set_notice({});
            g_emu_notice = false;
            coop::updates::hold(false);
        }
    }
    const int fake = g_fake_emu.load();
    if (fake == g_emu_checked || !coop::steam::ready()) return;
    g_emu_checked = fake;
    wchar_t module[MAX_PATH * 2] = {};
    if (HMODULE client = GetModuleHandleW(kClientDll)) GetModuleFileNameW(client, module, MAX_PATH * 2);
    const std::wstring steam_path = steam_check_reg(L"Software\\Valve\\Steam", L"SteamPath");
    const std::wstring active = steam_check_reg(L"Software\\Valve\\Steam\\ActiveProcess", kClientValue);
    const std::wstring m = steam_check_path(module), folder = steam_check_path(steam_path);
    const bool in_folder = !m.empty() && !folder.empty() && m.compare(0, folder.size() + 1, folder + L"\\") == 0;
    const bool official = fake != 1 && (in_folder || (folder.empty() && !m.empty() && m == steam_check_path(active)));
    const uint32_t asked = static_cast<uint32_t>(g_cfg.app_id), seen = coop::steam::app_id();
    const bool same_app = asked == 0 || seen == 0 || seen == asked;
    LOG_INFO("[coop] Steam check: steamclient %s, SteamPath %s, ActiveProcess %s, app %u (asked %u)%s: %s",
             steam_check_text(module).c_str(), steam_check_text(steam_path).c_str(), steam_check_text(active).c_str(),
             seen, asked, fake == 1 ? " (RemoteControl fakeemu 1)" : "",
             !official  ? "no official Steam client, a Steam emulator: the player is told (nothing is turned off)"
             : same_app ? "the official Steam client"
                        : "the official Steam client, as another app than the one asked for (only logged)");
    if (official || g_emu_told) return;
    g_emu_told = true;
    const LangPage own_text;  // the overlay draws these with a Windows font: the INI's Language (lang.h)
    coop::overlay::set_notice({TR(L"Steam emulator detected"),
                               tr(L"This game's steam_api.dll is a Steam emulator, not the Steam client."),
                               tr(L"Prepare to Co-op plays online through Steam's Spacewar (app 480),"),
                               tr(L"which an emulator cannot connect to, so other players cannot be reached."),
                               tr(L"Start the Steam version of Dark Souls through the Steam client to play online.")});
    g_emu_notice = true;
    coop::updates::hold(true);  // the update notice does not replace this one (it comes after)
    g_emu_notice_in_game = coop::game::in_game();
    g_emu_notice_at = GetTickCount64();
}

void tick() {
    if (!g_installed) return;
    __try {
        steam_check();
        tick_body();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int reported = 0;
        if (reported++ < 5) LOG_ERROR("[coop] Exception %08lX in the co-op tick", GetExceptionCode());
    }
}


// ---------------------------------------------------------------- FPS Unlock Settings: the co-op's page
// The options a player changes between sessions. A change goes to the session's settings at once when no session
// runs, else when it ends (session::reconfigure); the companions' health bars at once.
coop::session::Config g_menu_cfg;  // the page's copy (render thread only)

void menu_apply() { coop::session::reconfigure(g_menu_cfg); }
bool on(const char* v) { return v[0] == 't' || v[0] == 'T' || v[0] == '1'; }
// "Who can join" (3.3.0; the user, 2026-12-09: one choice in place of the Password and Free play rows' interplay, and
// names that say what is saved). The INI keeps its two keys and their meaning: a Password means the password's
// world; with none, FreePlay chooses between free play and the open world (no password, the usual rules, saved).
// The row moves those keys. Leaving "Password" puts the password by (LastPassword) and empties Password; coming back
// puts it in again. A password typed on its row chooses "Password".
// 3.5.0, "Friends only": a world that only the player's Steam friends and the players it invites can enter, with no
// password to agree on. In the INI: no Password and FriendsOnly = true. To the session it is a password's world whose
// password nobody knows (g_friends_secret, made anew each time the game starts): no search finds it and no knock
// proves it, so only the host's friends list and its invitations let anyone in (session.cpp, the hello). With it the
// Pilgrim's Lantern joins a friend's world (friends::join_best) in place of a search by password.
std::string g_menu_last_password;
std::string g_friends_secret;
bool g_menu_friends_only = false;       // the page's (render thread)
bool g_menu_friends_join = true;        // the FriendsJoin row's own value (a friends-only world lets friends in anyway)
const std::string& friends_secret() {
    if (g_friends_secret.empty()) {
        static const char kHex[] = "0123456789abcdef";
        g_friends_secret = "friends-only/";
        for (int i = 0; i < 8; ++i) {
            const unsigned int r = std::random_device{}();
            for (int n = 0; n < 8; ++n) g_friends_secret += kHex[(r >> (n * 4)) & 0xF];
        }
    }
    return g_friends_secret;
}
void menu_friends_only(bool on_now) {
    g_menu_friends_only = on_now;
    g_friends_only = on_now;
    settingspage_set("FriendsOnly", on_now ? "true" : "false");
    g_menu_cfg.friends_join = on_now || g_menu_friends_join;
    g_menu_cfg.friends_only = on_now;
}
// 3.5.0 (the user, 2026-12-11): "Password" and "Friends only" are one choice, "Friends / Password": the player's
// Steam friends and invited players come in, and with a password typed so does anyone who has it. With no password it
// is the friends-only world above (FriendsOnly in the INI); with one, the password's world as it always was.
const char* menu_who_now() {
    return g_menu_friends_only || !g_menu_cfg.password.empty() ? "password" : g_menu_cfg.free_play ? "freeplay" : "open";
}
// The world with no password that friends alone enter.
void menu_friends_world() {
    menu_friends_only(true);
    g_menu_cfg.password = friends_secret();
    g_menu_cfg.free_play = false;
    settingspage_set("FreePlay", "false");
}
void menu_who(const char* v) {
    const bool friends = std::strcmp(v, "password") == 0 || std::strcmp(v, "friends") == 0;
    const bool free = std::strcmp(v, "freeplay") == 0;
    if (friends) {
        if (!g_menu_friends_only && g_menu_cfg.password.empty()) {
            // From the open world or free play: the password put by when the player left this choice, else none.
            if (!g_menu_last_password.empty()) {
                g_menu_cfg.password = g_menu_last_password;
                settingspage_set("Password", g_menu_cfg.password.c_str());
            } else {
                menu_friends_world();
            }
        }
        LOG_INFO("[coop] Settings page: who can join: friends / password: our Steam friends and the players we invite%s",
                 g_menu_friends_only ? " (no password)" : ", and players with the password");
    } else {
        // The password the player typed, if one is in use, is put by (a friends-only world's secret is not one).
        if (g_menu_friends_only) {
            g_menu_cfg.password.clear();
        } else if (!g_menu_cfg.password.empty()) {
            g_menu_last_password = g_menu_cfg.password;
            settingspage_set("LastPassword", g_menu_last_password.c_str());
            g_menu_cfg.password.clear();
            settingspage_set("Password", "");
        }
        menu_friends_only(false);
        g_menu_cfg.free_play = free;
        settingspage_set("FreePlay", free ? "true" : "false");
        LOG_INFO("[coop] Settings page: who can join: %s",
                 free ? "free play: with no Password the bells look for the free play world, where nothing is saved"
                      : "the open world: with no Password the bells open and join the worlds of players without one, "
                        "under the usual rules and saved as usual");
    }
    menu_apply();
}
void menu_password(const char* v) {
    if (!v[0]) {
        // Nothing typed. In the open world or free play nothing changes; in "Friends / Password" the password is
        // taken away for good (not put by), and the world is the friends' alone.
        if (!g_menu_friends_only && g_menu_cfg.password.empty()) return;
        if (!g_menu_friends_only) {
            g_menu_last_password.clear();
            settingspage_set("LastPassword", "");
            menu_friends_world();
            LOG_INFO("[coop] Settings page: the password taken away: friends / password with no password");
        }
    } else {
        menu_friends_only(false);
        g_menu_cfg.password = v;
        g_menu_last_password = v;
    }
    settingspage_set("WhoCanJoin", menu_who_now());
    menu_apply();
}
void menu_max_players(const char* v) {
    g_menu_cfg.max_players =
        std::min(std::max(2, std::min(coop::players::kMaxPlayers, std::atoi(v))), coop::players::max_players());
    menu_apply();
}
void menu_invaders(const char* v) {
    g_menu_cfg.allow_invaders = on(v);
    menu_apply();
}
void menu_friends_join(const char* v) {
    g_menu_friends_join = on(v);
    g_menu_cfg.friends_join = g_menu_friends_only || g_menu_friends_join;
    menu_apply();
}
void menu_invasion_bonus(const char* v) {
    g_menu_cfg.invasion_bonus = on(v);
    menu_apply();
}
void menu_cooldown(const char* v) {
    g_menu_cfg.invasion_cooldown_s = static_cast<int>(std::atof(v) * 60.0 + 0.5);
    menu_apply();
}
void menu_level_gap(const char* v) {
    g_menu_cfg.invader_level_gap = levelcap::parse_gap(v);
    menu_apply();
}
void menu_extra_invaders(const char* v) {
    g_menu_cfg.extra_invaders = std::atoi(v);
    menu_apply();
}
void menu_protectors(const char* v) {
    g_menu_cfg.darkmoon_protectors = std::max(0, std::atoi(v));
    menu_apply();
}
void menu_rewards(const char* v) {
    g_menu_cfg.invasion_rewards = on(v);
    menu_apply();
}
void menu_messages_speed(const char* v) {
    coop::text::set_messages_ptde_speed(on(v));
}
void menu_seal_fogs(const char* v) {
    g_menu_cfg.seal_boss_fogs = on(v);
    menu_apply();
}
void menu_overhead(const char* v) {
    g_menu_cfg.overhead_display = std::atoi(v);
    menu_apply();
}
void menu_blossoms(const char* v) {
    g_menu_cfg.death_debuffs = on(v);
    menu_apply();
}
void menu_bloody(const char* v) {
    g_menu_cfg.bloody_mary = on(v);
    menu_apply();
}
// Dark Souls 1.0 (the FPS Unlock's v100.h): the setting is the FPS Unlock's own (DarkSouls10); the session decides who
// plays by it (session.cpp v100_tick).
void menu_v100(const char* v) { v100::set_own(on(v)); }
void menu_vicinity(const char* v) {
    g_menu_cfg.vicinity_scaling = on(v);
    menu_apply();
}
void menu_rate(const char* v) {
    g_menu_cfg.net_rate = std::atoi(v);
    menu_apply();
}
void menu_foot_ik(const char* v) { footik_set_players(on(v)); }
void menu_player_lights(const char* v) { coop::world::set_player_lights(on(v)); }
void menu_phantom_lights(const char* v) { coop::world::set_phantom_lights(on(v)); }
// OneTimeDrops (3.8.0, the user's ask of 2026-12-18): each player's own, at once (drops.cpp takes it at its tick).
void menu_one_time_drops(const char* v) { coop::drops::set_mode(coop::drops::mode_from(v)); }
void menu_share(const char* v) {
    g_menu_cfg.share_items = on(v);
    menu_apply();
}
void menu_covenant_summons(const char* v) {
    g_menu_cfg.covenant_summons = on(v);
    menu_apply();  // at once, in or out of a session (session::reconfigure_tick)
}

const SettingsMenuChoice kMenuPlayers[] = {{"64", L"64"}, {"48", L"48"}, {"32", L"32"}, {"24", L"24"},
                                           {"16", L"16"}, {"12", L"12"}, {"8", L"8"},   {"7", L"7"},
                                           {"6", L"6"},   {"5", L"5"},   {"4", L"4 (the game's)"},
                                           {"3", L"3"},   {"2", L"2"}};
const SettingsMenuChoice kMenuOnOff[] = {{"true", L"On"}, {"false", L"Off"}};
// Every minute up to the key's limit of 10 (3.2.0; the default first, as in every list here: 7 since 3.8.0).
const SettingsMenuChoice kMenuCooldown[] = {{"7", L"7 minutes"}, {"8", L"8 minutes"}, {"9", L"9 minutes"},
                                            {"10", L"10 minutes"}, {"0", L"Off"},     {"1", L"1 minute"},
                                            {"2", L"2 minutes"},  {"3", L"3 minutes"}, {"4", L"4 minutes"},
                                            {"5", L"5 minutes"},  {"6", L"6 minutes"}};
const SettingsMenuChoice kMenuLevelGap[] = {{"20", L"10% + 20 levels"}, {"30", L"10% + 30 levels"},
                                            {"40", L"10% + 40 levels"}, {"60", L"10% + 60 levels"},
                                            {"100", L"10% + 100 levels"}, {"off", L"No limit"}};
const SettingsMenuChoice kMenuOffOn[] = {{"false", L"Off"}, {"true", L"On"}};
const SettingsMenuChoice kMenuOneTimeDrops[] = {{"inventory", L"Into your inventory"},
                                                {"floor", L"On the floor; missed ones given"},
                                                {"off", L"Off: only your game's own", kSettingsChoiceWarn}};
const SettingsMenuChoice kMenuExtraInvaders[] = {{"1", L"Co-op players + 1"}, {"2", L"Co-op players + 2"},
                                                 {"3", L"Co-op players + 3"}, {"4", L"Co-op players + 4"},
                                                 {"8", L"Co-op players + 8"}, {"64", L"As many as fit"}};
const SettingsMenuChoice kMenuProtectors[] = {{"2", L"2"}, {"3", L"3"}, {"4", L"4"}, {"0", L"None"}, {"1", L"1"}};
const SettingsMenuChoice kMenuOverhead[] = {{"5", L"Name, level, ping, smoothing"}, {"4", L"Name, level and ping"},
                                            {"2", L"Name and level"}, {"1", L"Name and ping"},
                                            {"3", L"Name and deaths"}, {"0", L"Name only"}};
const SettingsMenuChoice kMenuRate[] = {{"60", L"60 a second"}, {"30", L"30 a second"}, {"15", L"15 a second"},
                                        {"6", L"6 a second (the game's)"}};
constexpr const wchar_t* kMenuNext = TR(L"Applies at once, or when your current session ends");
constexpr const wchar_t* kMenuHost = TR(L"As host; applies at once, or when your current session ends");
constexpr const wchar_t* kMenuFree = TR(L"Applies at once; in free play, when you are back at the title screen");
const SettingsMenuChoice kMenuWho[] = {{"password", L"Friends / Password (progress saved)"},
                                       {"open", L"Open world (progress saved)"},
                                       {"freeplay", L"Free play (progress not saved)"}};

const SettingsMenuRow kMenuRows[] = {
    {nullptr, L"Playing now", L"Who is playing with Prepare to Co-op now, from the activity page (zors.dev/ptc). "
     L"Counts only: no names.", nullptr, 0, nullptr, false, nullptr, nullptr, coop::activity::row_now,
     coop::activity::help_now},
    {nullptr, L"Open worlds (progress saved)", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::activity::row_open,
     coop::activity::help_open},
    {nullptr, L"Free play (progress not saved)", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::activity::row_free,
     coop::activity::help_free},
    {nullptr, L"Activity page", L"The whole picture, in a browser over the game: the worlds, their areas and soul "
     L"levels, covenants and invasions. It is zors.dev/ptc.", nullptr, 0, nullptr, false, nullptr, nullptr,
     coop::activity::row_page, nullptr, coop::activity::open_page},
    // 3.5.0, Steam friends (friends.h): the summary line, then a line for each friend who is playing (there only
    // while there is one; the label is the friend's name).
    {nullptr, L"Steam friends", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::row_summary,
     coop::friends::help_summary},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<0>, coop::friends::help<0>,
     coop::friends::action<0>, false, coop::friends::shown<0>, coop::friends::label<0>},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<1>, coop::friends::help<1>,
     coop::friends::action<1>, false, coop::friends::shown<1>, coop::friends::label<1>},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<2>, coop::friends::help<2>,
     coop::friends::action<2>, false, coop::friends::shown<2>, coop::friends::label<2>},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<3>, coop::friends::help<3>,
     coop::friends::action<3>, false, coop::friends::shown<3>, coop::friends::label<3>},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<4>, coop::friends::help<4>,
     coop::friends::action<4>, false, coop::friends::shown<4>, coop::friends::label<4>},
    {nullptr, L"", L"", nullptr, 0, nullptr, false, nullptr, nullptr, coop::friends::value<5>, coop::friends::help<5>,
     coop::friends::action<5>, false, coop::friends::shown<5>, coop::friends::label<5>},
    {"WhoCanJoin", L"Who can join", L"Friends / Password: your Steam friends, players you invite and, with a password "
     L"set (the row below), anyone who has it. Open world: anyone. Both save as usual. Free play: one world for "
     L"all, room for 64, nothing is saved.", kMenuWho, _countof(kMenuWho), menu_who,
     false, kMenuFree, nullptr, nullptr, nullptr, nullptr, true},
    {"Password", L"Password", L"Optional. Players with the same password find each other, Steam friends or not. Leave it "
     L"empty for a world of your Steam friends alone. Press A or Enter, type it, then Enter. Avoid #.", nullptr, 0, menu_password, true, kMenuNext},
    {"MaxPlayers", L"Players in a session", L"How many players your world holds as host: you, your guests and invaders "
     L"together.", kMenuPlayers, _countof(kMenuPlayers), menu_max_players, false, kMenuFree},
    {"DarkSouls10", L"Dark Souls 1.0", L"The true Dark Souls starts here. The game's rules as they were on its first "
     L"release: enemy souls, toughness and AI, weapon, armour and spell balance, drops and prices, equip load. Its "
     L"bugs and data mistakes stay fixed. As host, your world plays by your choice; in another player's world, by "
     L"theirs.", kMenuOffOn,
     _countof(kMenuOffOn), menu_v100, false,
     TR(L"Applies at once; enemies already loaded keep theirs until the next load screen")},
    {"DeathDebuffs", L"Crimson Blossoms", L"Each death in a session lowers your maximum HP until someone rests at a "
     L"bonfire.", kMenuOnOff, _countof(kMenuOnOff), menu_blossoms, false, kMenuNext},
    {"BloodyMary", L"Bloody Mary", L"Each co-op death makes the world's enemies hardier until someone rests at a "
     L"bonfire.", kMenuOnOff, _countof(kMenuOnOff), menu_bloody, false, kMenuHost},
    {"AllowInvaders", L"Invaders", L"Others may invade your session as evil spirits. Free play is always open to invaders.", kMenuOnOff, _countof(kMenuOnOff),
     menu_invaders, false, kMenuHost},
    {"InvasionDiscoveryBonus", L"Invasion bonus", L"While your world is open to invaders, you and your co-op players "
     L"have +50 item discovery.", kMenuOnOff, _countof(kMenuOnOff), menu_invasion_bonus, false, kMenuHost},
    {"InvasionCooldown", L"Invasion cooldown", L"After an invasion of your world, no other invader can come in for "
     L"this long.", kMenuCooldown, _countof(kMenuCooldown), menu_cooldown, false, kMenuHost},
    {"InvaderLevelGap", L"Invaders' soul level", L"How far above your world's strongest co-op player an invader's "
     L"soul level may be. A blade of the Darkmoon may be 10% + 60 levels above, or this if more.", kMenuLevelGap,
     _countof(kMenuLevelGap), menu_level_gap, false, kMenuHost},
    {"ExtraInvaders", L"Invaders at once", L"How many invaders your world takes at the same time: as many as its "
     L"co-op players (you and your guests), plus this many.", kMenuExtraInvaders, _countof(kMenuExtraInvaders),
     menu_extra_invaders, false, kMenuHost},
    {"DarkmoonProtectors", L"Blades of the Darkmoon", L"How many blades of the Darkmoon may come to your aid while "
     L"an invader is in your world.", kMenuProtectors, _countof(kMenuProtectors), menu_protectors, false, kMenuHost},
    {"InvasionRewards", L"Invasion rewards", L"Humanity for the side that wins an invasion of your world: the "
     L"invader, or you and your co-op players.", kMenuOnOff, _countof(kMenuOnOff), menu_rewards, false, kMenuNext},
    {"SealBossFogsDuringInvasions", L"Boss fogs shut during invasions", L"While an invader is in your world, boss "
     L"fog stays shut for you and your guests, so a fight with an invader cannot be ended by walking into a boss.",
     kMenuOffOn, _countof(kMenuOffOn), menu_seal_fogs, false, kMenuHost},
    {"CovenantSummons", TR(L"Covenant summons"), TR(L"As a Forest Hunter or a Blade of the Darkmoon, alone in your own world "
     L"(closed, or open with nobody in it), you are summoned when a world calls for your covenant, as wearing the "
     L"covenant's ring did. Off: as with the ring taken off."), kMenuOnOff, _countof(kMenuOnOff),
     menu_covenant_summons, false, TR(L"Applies at once")},
    {"VicinityScaling", L"Enemies scaled by nearby players", L"Each enemy is scaled for the co-op players near it "
     L"rather than for the whole session.", kMenuOnOff, _countof(kMenuOnOff), menu_vicinity, false, kMenuHost},
    {"OneTimeDrops", L"One-time drops", L"With others in your world: what enemies that never come back drop, "
     L"bosses' rewards, NPCs' gifts. Inventory: in at once, and any your game missed are given. Floor: you pick "
     L"them up, as in the game; missed ones are still given. Off: only your game's own.", kMenuOneTimeDrops,
     _countof(kMenuOneTimeDrops), menu_one_time_drops, false, L"Applies at once"},
    {"ShareDroppedItems", L"Shared drops", L"An item a co-op player drops lies on everyone's floor; the first to pick it "
     L"up has it.", kMenuOnOff, _countof(kMenuOnOff), menu_share, false, kMenuHost},
    {"FriendsJoin", L"Friends join without the password", L"As host: your Steam friends, and the Steam "
     L"friends of the players in your world, join from the Steam friends lines of their Co-op settings, without the "
     L"password. Off: friends need the password too. Players you invite come in either way.", kMenuOnOff, _countof(kMenuOnOff), menu_friends_join, false,
     TR(L"As host; applies at once")},
    {"OverheadPlayerDisplay", L"Health bars over players", L"What the floating health bar over another co-op player "
     L"shows besides the name.", kMenuOverhead, _countof(kMenuOverhead), menu_overhead, false, L"Applies at once"},
    {"FootIkPlayers", L"Players' feet on the ground", L"The other players' characters place their feet on stairs and "
     L"slopes, as yours does.", kMenuOnOff, _countof(kMenuOnOff), menu_foot_ik, false, L"Applies at once"},
    {"PlayerLights", L"Players' light", L"The other players' characters, human or hollow, carry the light around them "
     L"that the game gives only yours.", kMenuOnOff, _countof(kMenuOnOff), menu_player_lights, false,
     L"Applies at once"},
    {"PhantomLights", L"Phantoms' light", L"The same light on another player drawn as a phantom: white, gold, blue, red "
     L"or black.", kMenuOnOff, _countof(kMenuOnOff), menu_phantom_lights, false, L"Applies at once"},
    {"NetworkTickRate", L"Network updates", L"How often your session's games send where their players are. Lower it "
     L"if someone's upload is slow.", kMenuRate, _countof(kMenuRate), menu_rate, false, kMenuHost},
    {"MessagesPtdeSpeed", TR(L"Messages stay as long as on PTDE"),
     TR(L"Each showing of a message at the bottom of the screen lasts 2.2 seconds, as on Prepare to Die Edition. Off: "
     L"Remastered's 1.7 seconds."), kMenuOnOff, _countof(kMenuOnOff), menu_messages_speed, false, TR(L"Applies at once")},
};
}  // namespace

void coop_install_early(const CoopConfig& config) {
    g_cfg = config;
    g_enabled = g_cfg.enabled;
    // The game's own network code is guarded whether co-op is on or off, before any traffic.
    coop::netsafe::install();
    if (!g_enabled) return;
    title_install_early();  // the game's menu textures and title movie (title.cpp), before it makes its device
    const bool own_save = patch_save_extension(g_cfg.save_extension);
    coop::crterror::install();
    // Before the game makes its session and character managers.
    // 3.3.0: always room for as many players as a session can hold (the free play world's 64), whatever FreePlay
    // and MaxPlayers say: the room is fixed here, before the game makes its managers, and with it made the settings
    // page can raise MaxPlayers and turn free play on in the running game. MaxPlayers still limits the player's
    // own worlds (session.cpp, g_cfg.max_players). Up to 3.2.0 only FreePlay on made it (the default).
    coop::players::install_early(coop::players::kMaxPlayers);
    g_steam_hooked = coop::steam::install_early(static_cast<uint32_t>(g_cfg.app_id), &tick, coop::session::game_tag(),
                                                g_cfg.game_net_log);
    // The first start's question (firststart.h). Without this import there is none, and the co-op's save begins empty.
    if (own_save) coop::steam::when_started([] { coop::firststart::ask(g_cfg.save_extension, g_cfg.test_import); });
}

// Remastered: why a late failure leaves the co-op off, for the shell's refusal box (RC review, platform #4). What
// coop_install_early put in stays for the run: the cut-off (the shell's), the save file's name and the game's room for
// more players; the game's Steam calls pass straight to Steam (steam::activate is never called).
namespace {
std::string late_failure(const std::string& what) {
    g_enabled = false;
    std::string why = what + ". The co-op stays off; FromSoftware's servers stay cut off for this run";
    if (!g_ext_name.empty()) why += ", and the co-op's save file (DRAKS0005." + g_ext_name + ") is the one used";
    return why + ".";
}
}  // namespace

std::string coop_install(const CoopConfig& config) {
    coop::netsafe::report();
    if (!config.enabled) {
        LOG_INFO("[coop] Prepare to Co-op: off");
        return {};
    }
    LOG_INFO("[coop] Prepare to Co-op: build %s", PTC_COMMIT);
    LOG_INFO("[coop] Prepare to Co-op: on (Steam app %d, password %s, invaders %s, max %d players)", g_cfg.app_id,
             g_cfg.password[0] ? "set" : "EMPTY", g_cfg.allow_invaders ? "allowed" : "off",
             std::min(std::max(2, g_cfg.max_players), coop::players::max_players()));
    coop::players::log_status();
    LOG_INFO("[coop] %s", g_save_report.c_str());
    if (!g_steam_hooked) {
        LOG_ERROR("[coop] Could not hook the game's Steam calls; Prepare to Co-op is unavailable.");
        return late_failure("the game's Steam calls could not be hooked (the log says which)");
    }
    if (FPSU_DIAGNOSTICS && std::strcmp(g_cfg.test_refusal, "late") == 0) {
        LOG_ERROR("[coop] TestRefusal = late: the co-op's install stops here, as when a hook cannot be installed");
        return late_failure("TestRefusal = late (a diagnostics build's test of an install that fails after the early "
                            "hooks)");
    }
    const int failed = coop::rules::install();
    coop::rules::set_guest_world_events(g_cfg.guest_world_events);
    LOG_INFO("[coop] Guests run the world's events in their own game: %s", g_cfg.guest_world_events ? "yes" : "no (host only)");
    const bool texts = coop::text::install();
    coop::text::set_messages_ptde_speed(g_cfg.messages_ptde_speed);
    LOG_INFO("[coop] Messages stay on screen: %s (MessagesPtdeSpeed)",
             g_cfg.messages_ptde_speed ? "2.17 s a showing, as on PTDE" : "1.67 s a showing, Remastered's own");
    const bool world = coop::world::install();
    // NPC phantoms named by another game's handle (packets 48 and 49): without these a guest's game crashes on a
    // host's summon whose map it has not loaded.
    const bool summons = coop::summons::install();
    // Before the items and the rest handler that hands them out: with those in, a session could still start.
    if (failed || !world || !summons) {
        const int n = failed + (world ? 0 : 1) + (summons ? 0 : 1);
        LOG_ERROR("[coop] %d co-op hook(s) could not be installed; Prepare to Co-op is off to keep the game safe.", n);
        return late_failure(std::to_string(n) + " of the co-op's hooks could not be installed (the log names them): the "
                            "game's code there is not what the co-op expects, as with another build of the game or "
                            "another mod that changes it");
    }
    if (!coop::session::install_nameplate()) LOG_ERROR("[coop] Companion nameplates were not changed");
    if (!coop::session::install_invader_bars()) LOG_ERROR("[coop] Invaders still see no health bars");
    if (!coop::session::install_save_world()) {
        LOG_ERROR("[coop] A save in the host's world still takes the host's bonfire as our own last one");
    }
    // 3.1.0: free play's save vault (the game's file calls for its save file; freeplay.cpp). Without it there is no
    // free play, and the bells work as with FreePlay off.
    // 3.3.0: the vault goes in with FreePlay off too (it does nothing until free play arms it), so the settings
    // page can turn free play on in a game that has the room for it.
    const bool vault = coop::freeplay::install();
    if (g_cfg.free_play) {
        LOG_INFO("[coop] Free play (FreePlay): %s", !vault ? "NOT AVAILABLE here (the save file cannot be protected)"
                 : g_cfg.password[0] ? "on; a Password is set, so the bells host and join by it (free play needs none)"
                 : "on; no Password is set, so the Hearth Bell and the Pilgrim's Lantern look for the free play "
                   "world, and nothing done there is saved");
    } else {
        LOG_INFO("[coop] Free play (FreePlay): off%s", vault ? "; the settings page turns it on at once"
                 : "; NOT AVAILABLE here (the save file cannot be protected)");
    }
    coop::spectate::install();
    coop::visible::install();
    coop::floors::install();
    coop::deathtext::install();
    coop::drops::set_mode(static_cast<coop::drops::Mode>(g_cfg.one_time_drops));
    LOG_INFO("[coop] One-time drops with others in the world (OneTimeDrops): %s",
             g_cfg.one_time_drops == 1   ? "floor (on the floor as the game drops them; missed ones given)"
             : g_cfg.one_time_drops == 2 ? "off (only the game's own; nothing missed is given)"
                                         : "inventory (into the inventory; missed ones given)");
    coop::drops::install();
    coop::talk::install();
    if (coop::itemshare::install()) {
        coop::itemshare::set_enabled(g_cfg.share_items);
        LOG_INFO("[coop] Dropped items are shared with the co-op players: %s (ShareDroppedItems)",
                 g_cfg.share_items ? "yes" : "no");
    }
    footik_set_players(g_cfg.foot_ik_players);
    coop::world::set_player_lights(g_cfg.player_lights);
    coop::world::set_phantom_lights(g_cfg.phantom_lights);
    if (!coop::motion::install()) LOG_ERROR("[coop] Other players' gait and bonfire animations are not synced");
    coop::motion::set_bonfire_animations(g_cfg.bonfire_animations);
    coop::spectate::set_streaming(g_cfg.spectate_streaming);
    coop::farenemies::set_enabled(g_cfg.enemies_near_others);
    coop::modelwait::install();
    coop::parries::install();
    LOG_INFO("[coop] Bonfire animations are shown to the other players: %s", g_cfg.bonfire_animations ? "yes" : "no");
    coop::jolly::set_enabled(g_cfg.jolly_cooperation);
    coop::jolly::set_test(g_cfg.jolly_test);
    coop::ride::set_enabled(g_cfg.ride_sync);
    if (!g_cfg.ride_sync) LOG_INFO("[coop] RideSync off: riders on moving objects are measured, not placed");
    LOG_INFO("[coop] Jolly cooperation (Praise the Sun together): %s%s", g_cfg.jolly_cooperation ? "on" : "off",
             g_cfg.jolly_test ? " (JollyTest: Beckon alone counts)" : "");
    g_items = coop::items::install();
    if (g_items) coop::knell::install();
    coop::knell::set_soul_level_price(g_cfg.knell_soul_level);
    coop::items::set_use_handler(&use_item);
    coop::items::set_can_use(&can_use);
    coop::world::set_before_rest_handler(&before_rest);
    g_miracle = coop::world::set_homeward_state_handler(&homeward_state);
    if (!coop::netrate::install()) LOG_ERROR("[coop] Network rate: some of NetworkTickRate's parts are not available");
    coop::vanillamp::install();
    coop::indict::install();
    coop::netlog::install(g_cfg.network_event_log);
    coop::steam::set_link_unmodded(g_cfg.link_unmodded_games, &coop::netlog::link_count);
    coop::steam::set_cross_play(g_cfg.cross_play);
    coop::vagrants::install({g_cfg.vagrant_wanders, g_cfg.vagrant_stay, g_cfg.vagrant_pass_on_at_quit,
                             g_cfg.network_event_log, g_cfg.vagrant_spots_firelink, g_cfg.vagrant_cooldown,
                             g_cfg.vagrant_humanity, g_cfg.vagrant_check_on_arrival});
    coop::handout::install();
    if (!coop::aimsync::install()) LOG_ERROR("[coop] Aimed bullets: the bullet start is not the expected game code");
    coop::netrate::set_smoothing(g_cfg.net_smoothing);
    coop::netrate::set_dynamic(g_cfg.dynamic_smoothing);
    coop::world::set_blossom_counter(&blossom_count);
    if (g_items) coop::world::set_blossom_wither(&wither_blossoms);
    if (g_items) coop::world::set_blossom_give(&give_blossom);
    coop::world::Config wc;
    wc.death_debuffs = g_cfg.death_debuffs;
    wc.enemy_health = g_cfg.enemy_health;
    wc.enemy_damage = g_cfg.enemy_damage;
    wc.enemy_posture = g_cfg.enemy_posture;
    wc.boss_health = g_cfg.boss_health;
    wc.boss_damage = g_cfg.boss_damage;
    wc.boss_posture = g_cfg.boss_posture;
    coop::world::configure(wc);
    coop::session::Config cfg;
    cfg.password = g_cfg.password;
    const bool friends_only = !g_cfg.password[0] && g_cfg.friends_only;
    if (friends_only) cfg.password = friends_secret();
    cfg.allow_invaders = g_cfg.allow_invaders;
    cfg.friends_join = g_cfg.friends_join || friends_only;
    cfg.friends_only = friends_only;
    cfg.invasion_rewards = g_cfg.invasion_rewards;
    cfg.darkmoon_protectors = g_cfg.darkmoon_protectors;
    cfg.covenant_summons = g_cfg.covenant_summons;
    cfg.covenant_items = g_cfg.covenant_items;
    cfg.invasion_cooldown_s = g_cfg.invasion_cooldown_s;
    cfg.invader_level_gap = g_cfg.invader_level_gap;
    cfg.extra_invaders = g_cfg.extra_invaders;
    cfg.seal_boss_fogs = g_cfg.seal_boss_fogs;
    cfg.invasion_bonus = g_cfg.invasion_bonus;
    cfg.death_debuffs = g_cfg.death_debuffs;
    cfg.bloody_mary = g_cfg.bloody_mary;
    cfg.vicinity_scaling = g_cfg.vicinity_scaling;
    cfg.overhead_display = g_cfg.overhead_display;
    cfg.net_rate = g_cfg.net_rate;
    cfg.share_items = g_cfg.share_items;
    cfg.cross_play = g_cfg.cross_play;
    // (an INI with FriendsOnly and FreePlay both: friends only, and the key is put right)
    cfg.free_play = g_cfg.free_play && !friends_only;
    if (friends_only && g_cfg.free_play) settingspage_set("FreePlay", "false");
    cfg.free_realm = g_cfg.free_realm;
    // MaxPlayers is the session's limit (2 .. 8); the game's structures hold at least four, and more only when the
    // patches went in (players::max_players()), so a session never admits more than they hold.
    cfg.max_players = std::min(std::max(2, std::min(coop::players::kMaxPlayers, g_cfg.max_players)),
                               coop::players::max_players());
    const int scaling[6] = {g_cfg.enemy_health, g_cfg.enemy_damage, g_cfg.enemy_posture,
                            g_cfg.boss_health,  g_cfg.boss_damage,  g_cfg.boss_posture};
    std::copy(std::begin(scaling), std::end(scaling), cfg.scaling);
    cfg.test_protocol = g_cfg.test_protocol;
    cfg.test_version = g_cfg.test_version;
    coop::session::configure(cfg);
    // U1: always on (config.h, kCrossPlaySetting); a CrossPlay = false left in the INI is named here, once.
    LOG_INFO("[coop] Cross-play: %s%s",
             g_cfg.cross_play ? "players of the other Dark Souls can join us, and we them"
                              : "off (CrossPlay = false: sessions with our own game only)",
             g_cfg.cross_play_key_off ? " (the INI's CrossPlay = false, from a 2.9.0 test build, is no longer read: "
                                        "cross-play is always on)"
                                      : "");
    g_menu_cfg = cfg;
    g_menu_friends_only = friends_only;
    g_friends_only = friends_only;
    g_menu_friends_join = g_cfg.friends_join;
    if (friends_only) {
        LOG_INFO("[coop] Who can join: friends / password with no password (FriendsOnly): the Hearth Bell opens a "
                 "world for our Steam friends and the players we invite; the Pilgrim's Lantern joins a friend's world");
    }
    g_menu_last_password = g_cfg.password[0] ? g_cfg.password : g_cfg.last_password;
    // The co-op mod's translations (lang/<code>.txt, built into coop_lang_data.cpp) beside the FPS Unlock's.
    lang_register(kCoopLang);
    // 3.3.0 (the user, 2026-12-09): the Co-op page first, and the hint names what it holds.
    settingspage_add_page_first(TR(L"Co-op"), kMenuRows, _countof(kMenuRows));
    settingspage_set("WhoCanJoin", menu_who_now());
    settingspage_set_hint_words(TR(L"Y: Co-op activity and settings"));
    settingspage_set_title(TR(L"Prepare to Co-op Edition / FPS Unlock Settings"));
    coop::activity::start(g_cfg.show_activity);
    coop::friends::start(g_cfg.show_friends);
    static const char* const kOverhead[] = {"name only", "name and ping", "name and soul level", "name and deaths",
                                            "name, soul level and ping",
                                            "name, soul level, ping and smoothing"};
    const int overhead = g_cfg.overhead_display >= 0 && g_cfg.overhead_display <= 5 ? g_cfg.overhead_display : 5;
    LOG_INFO("[coop] Companion health bars show the %s", kOverhead[overhead]);
    LOG_INFO("[coop] Invasion rewards: %s", g_cfg.invasion_rewards ? "Humanity for the side that wins" : "off");
    LOG_INFO("[coop] Covenants: a deed pays a Humanity and the covenant's own reward (covenant.h); a Gravelord's Eye "
             "of Death or an indictment curses a world for 10 minutes and keeps the one who caused it open to "
             "invaders as long");
    LOG_INFO("[coop] Covenant summons (Forest Hunters, Blades of the Darkmoon): %s (CovenantSummons); our invaded "
             "world takes %d blade(s) (DarkmoonProtectors); the covenants' own orbs %s (CovenantItems)",
             g_cfg.covenant_summons ? "on" : "off", g_cfg.darkmoon_protectors,
             g_cfg.covenant_items ? "work through the mod" : "only say the game's multiplayer is off");
    if (g_cfg.invasion_cooldown_s > 0) {
        LOG_INFO("[coop] Invasion cooldown: no other invader for %d:%02d after an invasion of this world "
                 "(InvasionCooldown)", g_cfg.invasion_cooldown_s / 60, g_cfg.invasion_cooldown_s % 60);
    } else {
        LOG_INFO("[coop] Invasion cooldown: off (InvasionCooldown)");
    }
    if (g_cfg.invader_level_gap < 0) {
        LOG_INFO("[coop] Invaders' soul level: no limit (InvaderLevelGap off)");
    } else {
        LOG_INFO("[coop] Invaders' soul level: at most 10%% + %d above this world's strongest co-op player, a blade of "
                 "the Darkmoon's 10%% + %d (InvaderLevelGap)", g_cfg.invader_level_gap,
                 levelcap::window(g_cfg.invader_level_gap, true));
    }
    if (g_cfg.allow_invaders) {
        const int extra = std::max(1, std::min(coop::session::kMaxSessionPlayers, g_cfg.extra_invaders));
        LOG_INFO("[coop] Invaders at once: as many as this world's co-op players (the host and the guests) plus %d "
                 "(ExtraInvaders%s)", extra, extra != g_cfg.extra_invaders ? ", raised to the least" : "");
    }
    LOG_INFO("[coop] Item discovery bonus while this world is open to invaders: %s (InvasionDiscoveryBonus)",
             g_cfg.invasion_bonus ? "+50 for the host and its co-op players" : "off");
    LOG_INFO("[coop] Boss fogs while an invader is in this world: %s (SealBossFogsDuringInvasions)",
             g_cfg.seal_boss_fogs ? "shut for the host and the guests" : "open, as in vanilla");
    LOG_INFO("[coop] Network updates when hosting: %d a second (NetworkTickRate; guests use their host's); smoothing "
             "%d ms above 6 a second (NetworkSmoothing)%s",
             std::max(coop::netrate::kVanilla, std::min(coop::netrate::kMax, g_cfg.net_rate)),
             std::max(0, std::min(coop::netrate::kMaxSmoothing, g_cfg.net_smoothing)),
             g_cfg.dynamic_smoothing ? ", then each player's and enemy's own from how evenly their updates come, "
                                       "25 to 200 ms (DynamicSmoothing)"
                                     : "");
    g_installed = true;
    coop::steam::activate();  // the game's Steam calls through the co-op from here (passed straight on until now)
    if (g_cfg.check_updates) {
        coop::updates::start(g_cfg.test_version);
    } else {
        LOG_INFO("[coop] Update check: off (CheckForUpdates)");
    }
    LOG_INFO("[coop] Ready. Co-op items %s. %sKeys: Ctrl+F1 host, Ctrl+F2 join, Ctrl+F3 leave, Ctrl+F4 invade%s.",
             g_items ? "given at every bonfire rest" : "UNAVAILABLE", texts ? "" : "(On-screen texts unavailable.) ",
             g_cfg.hotkeys ? "" : " (off)");
    return {};
}

bool coop_enabled() { return g_enabled; }
void coop_fake_emu(bool on) { g_fake_emu = on ? 1 : 0; }
