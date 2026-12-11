// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "friends.h"
#include "lang.h"

#include "game.h"
#include "knell.h"
#include "log.h"
#include "session.h"
#include "settingspage.h"
#include "steam.h"
#include "text.h"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace coop::friends {
namespace {

// ---------------------------------------------------------------- what a game leaves for its friends
// The words a game leaves for its Steam friends (rich presence keys). "ptc" marks a game with the mod; the rest is
// only there while it is in a world a friend could come to (its own as host, or one it is a co-op guest in).
constexpr const char* kKeyMod = "ptc";            // "1"
constexpr const char* kKeyProtocol = "ptc_proto";
constexpr const char* kKeyLobby = "ptc_lobby";    // decimal; "" in no world
constexpr const char* kKeyHost = "ptc_host";      // the world's host, decimal
constexpr const char* kKeyMap = "ptc_map";        // hex map id
constexpr const char* kKeyPlayers = "ptc_n";
constexpr const char* kKeyKind = "ptc_kind";      // "free", "open", "password"; a guest: "guest"
constexpr const char* kKeyFriends = "ptc_friends";  // "1": the host lets its Steam friends in
constexpr const char* kKeyPassKey = "ptc_key";    // the password's key, as the lobby carries it
constexpr const char* kKeyStatus = "status";      // Steam's own line for the friends list

constexpr double kPublishEvery = 2.0;    // our words are looked over this often (sent only when they changed)
constexpr double kListEvery = 60.0;      // the friends list is read anew
constexpr double kKnownEvery = 3.0;      // friends who play are read again this often
constexpr int kScanPerTick = 2;          // friends looked at per frame in between (a Steam call each)
constexpr double kInviteFor = 10 * 60.0; // an invitation stands this long
constexpr double kNoticeGap = 15 * 60.0; // a friend's world is announced no more often than this

struct Friend {
    uint64_t id = 0;
    std::string name;
    uint32_t protocol = 0;
    uint64_t lobby = 0, host = 0;
    int map = 0, players = 0;
    std::string kind, key;
    bool lets_friends = false;
    bool fake = false;  // a test's stand-in
};

enum class State {
    Invites,       // invited us: A joins
    Join,          // in a world we may enter: A joins
    NeedsPassword, // in a world that asks for its password
    FreePlay,      // in the free play world
    OtherVersion,  // another protocol
    CanInvite,     // in no world, and we host one: A invites
    Invited,       // ... and we invited them
    Playing,       // in no world, and we host none
};

struct Slot {
    uint64_t id = 0, lobby = 0;
    std::wstring name;
    State state = State::Playing;
    int map = 0, players = 0;
    bool guest = false;  // in another host's world
    std::wstring host;   // ... whose
};

bool g_on = false;
bool g_started = false;

// Game thread.
std::vector<uint64_t> g_list;         // the friends list
size_t g_cursor = 0;
double g_list_at = -1e9, g_known_at = -1e9, g_publish_at = -1e9;
std::map<uint64_t, Friend> g_playing; // friends whose game runs the mod
std::map<uint64_t, Friend> g_fakes;   // a test's
struct Invite { uint64_t lobby = 0; double at = 0; };
std::map<uint64_t, Invite> g_invites;   // friends who invited us
std::map<uint64_t, double> g_invited;   // friends we invited
std::map<uint64_t, double> g_noticed;   // friends whose world we announced
std::map<std::string, std::string> g_published;
bool g_first_scan_done = false;

// Render thread reads, game thread writes.
std::mutex g_lock;
std::vector<Slot> g_slots;
int g_total = 0;        // friends playing (may be more than the slots)
bool g_ready = false;   // Steam's friends calls are there
LONG g_request_slot = -1;  // the row chosen on the page (render thread -> game thread)
LONG64 g_test_join = 0;    // diagnostics: a lobby to join as if its friend's row had been chosen

double now() { return GetTickCount64() / 1000.0; }

std::wstring fmt(const wchar_t* pattern, const std::wstring& arg) {
    std::wstring s(pattern);
    const size_t at = s.find(L"{}");
    if (at != std::wstring::npos) s.replace(at, 2, arg);
    return s;
}

void put(wchar_t* out, int size, const std::wstring& s) {
    if (size > 0) wcsncpy_s(out, size, s.c_str(), _TRUNCATE);
}

// "the Undead Burg" -> "Undead Burg" at the start of a row's value.
std::wstring area_of(int map) {
    const char* a = map ? knell::area(map) : nullptr;
    if (!a) return L"";
    std::wstring w = text::widen(a);
    if (w.rfind(L"the ", 0) == 0) w = w.substr(4);
    return w;
}

// ---------------------------------------------------------------- our own words
void publish() {
    session::FriendWorld w;
    const bool in_world = session::friend_world(&w);
    std::map<std::string, std::string> words;
    words[kKeyMod] = "1";
    words[kKeyProtocol] = std::to_string(w.protocol);
    char b[32];
    if (in_world) {
        words[kKeyLobby] = std::to_string(w.lobby);
        words[kKeyHost] = std::to_string(w.host);
        std::snprintf(b, sizeof(b), "%08X", static_cast<unsigned>(w.map));
        words[kKeyMap] = b;
        words[kKeyPlayers] = std::to_string(w.players);
        words[kKeyKind] = w.free ? "free" : !w.hosting ? "guest" : w.open ? "open" : "password";
        words[kKeyFriends] = w.hosting && w.friends ? "1" : "0";
        words[kKeyPassKey] = w.hosting && !w.free ? w.key : "";
        const char* area = w.map ? knell::area(w.map) : nullptr;
        std::string status = "Prepare to Co-op";
        if (area) status += std::string(": ") + area;
        if (w.players > 1) status += " (" + std::to_string(w.players) + " players)";
        words[kKeyStatus] = status;
    } else {
        for (const char* k : {kKeyLobby, kKeyHost, kKeyMap, kKeyPlayers, kKeyKind, kKeyFriends, kKeyPassKey}) words[k] = "";
        words[kKeyStatus] = "Prepare to Co-op";
    }
    for (const auto& kv : words) {
        auto was = g_published.find(kv.first);
        if (was != g_published.end() && was->second == kv.second) continue;
        steam::set_presence(kv.first.c_str(), kv.second.c_str());
        g_published[kv.first] = kv.second;
    }
}

// ---------------------------------------------------------------- our friends' words
bool read_friend(uint64_t id, Friend* out) {
    if (steam::friend_app(id) != steam::app_id()) return false;
    if (steam::friend_presence(id, kKeyMod) != "1") return false;
    Friend f;
    f.id = id;
    f.name = steam::persona(id);
    f.protocol = static_cast<uint32_t>(std::strtoul(steam::friend_presence(id, kKeyProtocol).c_str(), nullptr, 10));
    f.lobby = std::strtoull(steam::friend_presence(id, kKeyLobby).c_str(), nullptr, 10);
    if (f.lobby) {
        f.host = std::strtoull(steam::friend_presence(id, kKeyHost).c_str(), nullptr, 10);
        f.map = static_cast<int>(std::strtoul(steam::friend_presence(id, kKeyMap).c_str(), nullptr, 16));
        f.players = std::atoi(steam::friend_presence(id, kKeyPlayers).c_str());
        f.kind = steam::friend_presence(id, kKeyKind);
        f.key = steam::friend_presence(id, kKeyPassKey);
        f.lets_friends = steam::friend_presence(id, kKeyFriends) == "1";
    }
    *out = f;
    return true;
}

void look_at(uint64_t id) {
    Friend f;
    if (read_friend(id, &f)) {
        const bool fresh = !g_playing.count(id);
        g_playing[id] = f;
        if (fresh) LOG_INFO("[coop] Friends: %s is playing Prepare to Co-op%s", f.name.c_str(), f.lobby ? ", in a world" : "");
    } else if (g_playing.erase(id)) {
        LOG_INFO("[coop] Friends: %s is no longer playing", steam::persona(id).c_str());
    }
}

const Friend* known(uint64_t id) {
    auto f = g_fakes.find(id);
    if (f != g_fakes.end()) return &f->second;
    auto p = g_playing.find(id);
    return p != g_playing.end() ? &p->second : nullptr;
}

// What choosing this friend's row would do, as things stand.
State state_of(const Friend& f, const session::FriendWorld& mine, bool hosting) {
    const auto inv = g_invites.find(f.id);
    if (inv != g_invites.end() && (!f.lobby || f.lobby == inv->second.lobby)) return State::Invites;
    if (f.protocol && mine.protocol && f.protocol != mine.protocol) return State::OtherVersion;
    if (!f.lobby) {
        if (!hosting || mine.free) return State::Playing;
        return g_invited.count(f.id) ? State::Invited : State::CanInvite;
    }
    if (f.kind == "free") return State::FreePlay;
    // The world's host decides. A friend who is a guest there carries no word on that: the host's own words do, if
    // the host is our friend too.
    const Friend* host = f.host == f.id ? &f : known(f.host);
    if (host && host->lobby == f.lobby) {
        if (host->lets_friends && (host->fake || steam::is_friend(host->id))) return State::Join;
        if (!host->key.empty() && host->key == mine.key) return State::Join;
        if (g_invites.count(host->id)) return State::Invites;
    }
    return State::NeedsPassword;
}

int rank(State s) {
    switch (s) {
        case State::Invites: return 0;
        case State::Join: return 1;
        case State::CanInvite: return 2;
        case State::Invited: return 3;
        case State::NeedsPassword: return 4;
        case State::FreePlay: return 5;
        case State::Playing: return 6;
        default: return 7;
    }
}

void rebuild() {
    session::FriendWorld mine;
    const bool in_world = session::friend_world(&mine);
    const bool hosting = in_world && mine.hosting;
    std::vector<Slot> slots;
    auto add = [&](const Friend& f) {
        Slot s;
        s.id = f.id;
        s.name = text::widen(f.name);
        s.state = state_of(f, mine, hosting);
        s.lobby = s.state == State::Invites && g_invites.count(f.id) ? g_invites[f.id].lobby : f.lobby;
        s.map = f.map;
        s.players = f.players;
        s.guest = f.lobby && f.host && f.host != f.id;
        if (s.guest) s.host = text::widen(known(f.host) ? known(f.host)->name : steam::persona(f.host));
        // (A friend in the world we are in ourselves needs no line.)
        if (in_world && f.lobby && f.lobby == mine.lobby) return;
        slots.push_back(std::move(s));
    };
    for (const auto& kv : g_fakes) add(kv.second);
    for (const auto& kv : g_playing) {
        if (!g_fakes.count(kv.first)) add(kv.second);
    }
    // An invitation from a friend whose words have not come yet still shows.
    for (const auto& kv : g_invites) {
        if (known(kv.first)) continue;
        Slot s;
        s.id = kv.first;
        s.lobby = kv.second.lobby;
        s.name = text::widen(steam::persona(kv.first));
        s.state = State::Invites;
        slots.push_back(std::move(s));
    }
    std::stable_sort(slots.begin(), slots.end(), [](const Slot& a, const Slot& b) {
        if (rank(a.state) != rank(b.state)) return rank(a.state) < rank(b.state);
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    const int total = static_cast<int>(slots.size());
    if (slots.size() > kSlots) slots.resize(kSlots);
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        changed = total != g_total || slots.size() != g_slots.size();
        for (size_t i = 0; !changed && i < slots.size(); ++i) {
            const Slot& a = slots[i];
            const Slot& b = g_slots[i];
            changed = a.id != b.id || a.lobby != b.lobby || a.state != b.state || a.map != b.map ||
                      a.players != b.players || a.name != b.name || a.host != b.host;
        }
        if (changed) {
            g_slots = slots;
            g_total = total;
        }
    }
    if (changed && settingspage_is_open()) settingspage_refresh();
}

// A friend whose world we could enter now is announced once (and again only after a while), to a player standing in
// their own world. Friends already there when the game starts are told once the character is loaded.
void notices() {
    session::FriendWorld mine;
    const double t = now();
    if (session::friend_world(&mine) && mine.hosting && !mine.free) {
        // A host is told once of a friend who started playing and could be invited.
        for (const auto& kv : g_fakes.empty() ? g_playing : g_fakes) {
            const Friend& f = kv.second;
            if (f.lobby || state_of(f, mine, true) != State::CanInvite) continue;
            auto told = g_noticed.find(f.id);
            if (told != g_noticed.end() && t - told->second < kNoticeGap) continue;
            g_noticed[f.id] = t;
            session::tell(fmt(TR(L"Your friend {} is playing: invite them from the Co-op settings"), text::widen(f.name)));
        }
        return;
    }
    if (!session::can_join_friend()) return;
    for (const auto& kv : g_fakes.empty() ? g_playing : g_fakes) {
        const Friend& f = kv.second;
        if (!f.lobby || f.host != f.id) continue;  // the host's own line speaks for its world
        if (state_of(f, mine, false) != State::Join) continue;
        auto told = g_noticed.find(f.id);
        if (told != g_noticed.end() && t - told->second < kNoticeGap) continue;
        g_noticed[f.id] = t;
        const std::wstring area = f.map && knell::area(f.map) ? text::widen(knell::area(f.map)) : L"";
        const std::wstring name = text::widen(f.name);
        session::tell(area.empty() ? fmt(TR(L"Your friend {} opened a world"), name)
                                   : fmt(fmt(TR(L"Your friend {} is playing in {}"), name).c_str(), area));
        session::tell(TR(L"To join: the Co-op settings (F1, or Y in the start menu), then their name"));
    }
}

void handle_request() {
    if (const LONG64 lobby = InterlockedExchange64(&g_test_join, 0)) {
        session::join_friend(static_cast<uint64_t>(lobby), steam::self());
    }
    const LONG slot = InterlockedExchange(&g_request_slot, -1);
    if (slot < 0) return;
    Slot s;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (slot >= static_cast<LONG>(g_slots.size())) return;
        s = g_slots[slot];
    }
    char name[128];
    WideCharToMultiByte(CP_UTF8, 0, s.name.c_str(), -1, name, sizeof(name), nullptr, nullptr);
    switch (s.state) {
        case State::Invites:
        case State::Join:
            LOG_INFO("[coop] Friends: the player chose %s (%s)", name, s.state == State::Invites ? "their invitation" : "join");
            if (g_fakes.count(s.id)) {
                LOG_INFO("[coop] Friends: (a test's stand-in: nothing is joined)");
                break;
            }
            session::join_friend(s.lobby, s.id);
            g_invites.erase(s.id);
            break;
        case State::CanInvite:
            LOG_INFO("[coop] Friends: the player chose %s (invite)", name);
            if (g_fakes.count(s.id) || session::invite_friend(s.id)) g_invited[s.id] = now();
            break;
        default:
            break;
    }
    rebuild();
}

void on_invite(uint64_t from, uint64_t lobby) {
    if (!g_on || !from || !lobby) return;
    session::FriendWorld mine;
    if (session::friend_world(&mine) && mine.lobby == lobby) return;  // (already there)
    const bool fresh = !g_invites.count(from) || g_invites[from].lobby != lobby;
    g_invites[from] = Invite{lobby, now()};
    look_at(from);
    rebuild();
    if (!fresh) return;
    session::tell(fmt(TR(L"{} invites you to their world"), text::widen(steam::persona(from))));
    session::tell(TR(L"To join: the Co-op settings (F1, or Y in the start menu), then their name"));
}

// The player's own "join" in Steam (an accepted invitation): the same as choosing the row.
void on_join_request(uint64_t from, uint64_t lobby) {
    if (!g_on || !lobby) return;
    LOG_INFO("[coop] Friends: Steam passes on the player's wish to join %s", steam::persona(from).c_str());
    g_invites[from] = Invite{lobby, now()};
    session::join_friend(lobby, from);
    if (!session::can_join_friend()) rebuild();  // (it stays listed, to be chosen once the player can)
}

}  // namespace

void start(bool on) {
    g_on = on;
    LOG_INFO("[coop] Steam friends: %s", on ? "ShowFriends is on: friends who play are listed in the Co-op settings, "
                                              "and ours may see where we play"
                                            : "off (ShowFriends): nothing is left for friends, read or listed");
}

void tick() {
    if (!g_on) return;
    if (!g_started) {
        if (!steam::ready() || !steam::self()) return;
        g_started = true;
        const bool ready = steam::friends_ready();
        {
            std::lock_guard<std::mutex> lock(g_lock);
            g_ready = ready;
        }
        if (!ready) {
            g_on = false;
            return;
        }
        steam::on_lobby_invite(on_invite);
        steam::on_join_request(on_join_request);
    }
    const double t = now();
    if (t - g_publish_at >= kPublishEvery) {
        g_publish_at = t;
        publish();
    }
    if (t - g_list_at >= kListEvery) {
        g_list_at = t;
        g_list = steam::friends();
        if (g_cursor >= g_list.size()) g_cursor = 0;
    }
    // The whole list a few friends a frame (a Steam call each), the ones who play more often.
    for (int i = 0; i < kScanPerTick && !g_list.empty(); ++i) {
        if (g_cursor >= g_list.size()) {
            g_cursor = 0;
            if (!g_first_scan_done) {
                g_first_scan_done = true;
                LOG_INFO("[coop] Friends: %zu Steam friends looked at, %zu playing Prepare to Co-op", g_list.size(),
                         g_playing.size());
            }
        }
        look_at(g_list[g_cursor++]);
    }
    bool again = false;
    if (t - g_known_at >= kKnownEvery) {
        g_known_at = t;
        again = true;
        std::vector<uint64_t> ids;
        for (const auto& kv : g_playing) ids.push_back(kv.first);
        for (uint64_t id : ids) look_at(id);
        for (auto it = g_invites.begin(); it != g_invites.end();) {
            it = t - it->second.at > kInviteFor ? g_invites.erase(it) : std::next(it);
        }
        for (auto it = g_invited.begin(); it != g_invited.end();) {
            it = t - it->second > kInviteFor ? g_invited.erase(it) : std::next(it);
        }
    }
    handle_request();
    if (again) {
        rebuild();
        if (g_first_scan_done || !g_fakes.empty()) notices();
    }
}

// ---------------------------------------------------------------- the Co-op page's lines (render thread)
void row_summary(wchar_t* out, int size) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_on && !g_ready) {
        put(out, size, g_started ? tr(L"not available with this steam_api.dll") : tr(L"off (ShowFriends)"));
    } else if (g_total == 0) {
        put(out, size, tr(L"none playing right now"));
    } else {
        wchar_t b[96];
        _snwprintf_s(b, _TRUNCATE, tr(L"%d playing"), g_total);
        put(out, size, b);
    }
}

void help_summary(wchar_t* out, int size) {
    put(out, size, tr(L"Your Steam friends who are playing Prepare to Co-op, on either edition, are listed below this "
                      L"line. Choose a friend who is in a world to join it without the password; as host, choose one "
                      L"who is not to invite them. Only your Steam friends see where you play (ShowFriends)."));
}

bool slot_shown(int slot) {
    std::lock_guard<std::mutex> lock(g_lock);
    return slot >= 0 && slot < static_cast<int>(g_slots.size());
}

void slot_label(int slot, wchar_t* out, int size) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (slot < 0 || slot >= static_cast<int>(g_slots.size())) return put(out, size, L"");
    put(out, size, L"  " + g_slots[slot].name);
}

void slot_value(int slot, wchar_t* out, int size) {
    Slot s;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (slot < 0 || slot >= static_cast<int>(g_slots.size())) return put(out, size, L"");
        s = g_slots[slot];
    }
    std::wstring where = area_of(s.map);
    if (s.players > 1) {
        wchar_t b[64];
        _snwprintf_s(b, _TRUNCATE, tr(L"%d players"), s.players);
        where += (where.empty() ? L"" : L", ") + std::wstring(b);
    }
    const std::wstring sep = where.empty() ? L"" : L". ";
    switch (s.state) {
        case State::Invites: put(out, size, tr(L"invites you. A / Enter: join")); break;
        case State::Join: put(out, size, where + sep + tr(L"A / Enter: join")); break;
        case State::NeedsPassword:
            put(out, size, where.empty() ? std::wstring(tr(L"needs their password"))
                                         : where + L" (" + tr(L"needs their password") + L")");
            break;
        case State::FreePlay: put(out, size, tr(L"in free play")); break;
        case State::OtherVersion: put(out, size, tr(L"on another version of the mod")); break;
        case State::CanInvite: put(out, size, tr(L"A / Enter: invite to your world")); break;
        case State::Invited: put(out, size, tr(L"invited")); break;
        default: put(out, size, tr(L"playing, in no world")); break;
    }
}

void slot_help(int slot, wchar_t* out, int size) {
    Slot s;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (slot < 0 || slot >= static_cast<int>(g_slots.size())) return put(out, size, L"");
        s = g_slots[slot];
    }
    std::wstring text;
    switch (s.state) {
        case State::Invites:
            text = tr(L"This friend invited you to their world. A or Enter joins it now, as the Crystal Eye Orb does: "
                      L"you arrive at the host's last bonfire, in your own body. No password is needed.");
            break;
        case State::Join:
            text = s.guest ? fmt(tr(L"This friend is in {}'s world. "), s.host) : std::wstring();
            text += tr(L"A or Enter joins this world now, as the Crystal Eye Orb does: you arrive at the host's last "
                       L"bonfire, in your own body. No password is needed.");
            break;
        case State::NeedsPassword:
            text = s.guest ? fmt(tr(L"This friend is in {}'s world. "), s.host) : std::wstring();
            text += tr(L"Its host lets in players with its password only. Ask for the password, or ask the host to "
                       L"invite you or to turn on \"Friends join without the password\".");
            break;
        case State::FreePlay:
            text = tr(L"This friend is in the free play world, where nothing is saved. To go there too, set \"Who can "
                      L"join\" to Free play and use the Crystal Eye Orb.");
            break;
        case State::OtherVersion:
            text = tr(L"This friend's Prepare to Co-op speaks another version of the co-op: update both games to play "
                      L"together.");
            break;
        case State::CanInvite:
            text = tr(L"A or Enter invites this friend to your world. Their game tells them at once, and they join "
                      L"from their own Co-op settings without the password.");
            break;
        case State::Invited:
            text = tr(L"You invited this friend. They join from their own Co-op settings; the invitation stands while "
                      L"your world is open.");
            break;
        default:
            text = tr(L"This friend is playing in their own world. Open your world with the Blessed Eye Orb to invite "
                      L"them, or wait for them to open theirs.");
            break;
    }
    put(out, size, text);
}

void slot_action(int slot) {
    State state;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (slot < 0 || slot >= static_cast<int>(g_slots.size())) return;
        state = g_slots[slot].state;
    }
    if (state != State::Invites && state != State::Join && state != State::CanInvite) return;
    InterlockedExchange(&g_request_slot, slot);
    // A join is watched in the game, not on the page.
    if (state != State::CanInvite) settingspage_set_open(false);
}

// ---------------------------------------------------------------- diagnostics
// `friends`: what the game sees. `friends fake NAME KIND [MAP_HEX PLAYERS]`: a stand-in friend for a test on one PC
// (KIND: idle, friends, password, samekey, free, old, invite); `friends clear`; `friends choose N`: A on line N;
// `friends own`: our own words read back from Steam; `friends join LOBBY`: a join straight to that lobby.
bool remote(const char* line, char* reply, size_t size) {
    char cmd[32] = "", a[64] = "", b[32] = "", c[32] = "", d[32] = "";
    const int n = std::sscanf(line, "%31s %63s %31s %31s %31s", cmd, a, b, c, d);
    if (n < 1 || std::strcmp(cmd, "friends") != 0) return false;
    // (Read by the game thread's tick too: a test's commands come between frames often enough, and a torn read here
    // costs one wrong line of a diagnostics answer.)
    if (n >= 2 && std::strcmp(a, "clear") == 0) {
        g_fakes.clear();
        std::snprintf(reply, size, "stand-in friends cleared");
        return true;
    }
    if (n >= 2 && std::strcmp(a, "choose") == 0) {
        InterlockedExchange(&g_request_slot, std::atoi(b));
        std::snprintf(reply, size, "line %d chosen", std::atoi(b));
        return true;
    }
    if (n >= 4 && std::strcmp(a, "fake") == 0) {
        session::FriendWorld mine;
        session::friend_world(&mine);
        Friend f;
        f.fake = true;
        f.id = 0x0110000100000000ull + 0x900000 + g_fakes.size();
        f.name = b;
        f.protocol = mine.protocol;
        const std::string kind = c;
        if (kind != "idle" && kind != "invite") {
            f.lobby = 0x0186000000000000ull + f.id;
            f.host = f.id;
            f.map = n >= 5 ? static_cast<int>(std::strtoul(d, nullptr, 16)) : 0x0A010000;
            f.players = 2;
            f.kind = kind == "free" ? "free" : "password";
            f.lets_friends = kind == "friends";
            f.key = kind == "samekey" ? mine.key : "0000000000000000";
            if (kind == "old") f.protocol = mine.protocol + 1;
        }
        g_fakes[f.id] = f;
        if (kind == "invite") g_invites[f.id] = Invite{0x0186000000000000ull + f.id, now()};
        std::snprintf(reply, size, "stand-in friend %s (%s) added", b, c);
        return true;
    }
    if (n >= 3 && std::strcmp(a, "join") == 0) {
        InterlockedExchange64(&g_test_join, static_cast<LONG64>(std::strtoull(b, nullptr, 10)));
        std::snprintf(reply, size, "joining lobby %s as a friend's", b);
        return true;
    }
    if (n >= 2 && std::strcmp(a, "own") == 0) {
        // Our own words as Steam gives them back (the read by method number, on ourselves).
        std::string out = "ours as read back:";
        for (const char* k : {kKeyMod, kKeyProtocol, kKeyLobby, kKeyHost, kKeyMap, kKeyPlayers, kKeyKind, kKeyFriends,
                              kKeyPassKey, kKeyStatus}) {
            out += std::string(" ") + k + "=[" + steam::friend_presence(steam::self(), k) + "]";
        }
        out += " app " + std::to_string(steam::friend_app(steam::self()));
        std::snprintf(reply, size, "%s", out.c_str());
        return true;
    }
    std::string out;
    char row[256];
    std::snprintf(row, sizeof(row), "on %d, ready %d, list %zu, playing %zu, stand-ins %zu, invitations %zu; lines:",
                  g_on ? 1 : 0, g_ready ? 1 : 0, g_list.size(), g_playing.size(), g_fakes.size(), g_invites.size());
    out = row;
    std::lock_guard<std::mutex> lock(g_lock);
    for (size_t i = 0; i < g_slots.size(); ++i) {
        const Slot& s = g_slots[i];
        char name[96];
        WideCharToMultiByte(CP_UTF8, 0, s.name.c_str(), -1, name, sizeof(name), nullptr, nullptr);
        std::snprintf(row, sizeof(row), " [%zu] %s state %d map %08X players %d;", i, name, static_cast<int>(s.state),
                      static_cast<unsigned>(s.map), s.players);
        out += row;
    }
    std::snprintf(reply, size, "%s", out.c_str());
    return true;
}

}  // namespace coop::friends
