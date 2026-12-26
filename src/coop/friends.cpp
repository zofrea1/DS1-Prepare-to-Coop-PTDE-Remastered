// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "friends.h"
#include "lang.h"

#include "game.h"
#include "knell.h"
#include "log.h"
#include "../shared/protocol.h"
#include "session.h"
#include "settingspage.h"
#include "steam.h"
#include "text.h"

#define NOMINMAX
#include <functional>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace coop::friends {
namespace {

// ---------------------------------------------------------------- how friends are found
// Two ways, and a friend found by either is listed:
//  1. Lobbies. Every world has a lobby that says its host ("ptdesc_host"), and a game alone with its world closed
//     keeps an extras-only lobby that says the same (online extras). A search for each kind, and the lobbies whose
//     host is a Steam friend, give the friends who host and the friends who play alone; the world's lobby data gives
//     its area, its players and whether we may enter. These are the calls the mod's own searches have always made.
//  2. Words left for friends (Steam's rich presence): each game says that it runs the mod and which lobby it is in.
//     This also finds a friend who is a guest in a world, and worlds beyond a search's result count. Steam passes
//     the words between friends in one app; a game shown to friends as Dark Souls itself (the achievements helper
//     runs as the real game) may not get them across, which is why this is the second way and not the only one.
constexpr const char* kKeyMod = "ptc";          // "1"
constexpr const char* kKeyLobby = "ptc_lobby";  // decimal; "" in no world
constexpr const char* kKeyStatus = "status";    // Steam's own line for the friends list

constexpr double kPublishEvery = 2.0;    // our words are looked over this often (sent only when they changed)
constexpr double kListEvery = 60.0;      // the friends list is read anew
constexpr double kKnownEvery = 3.0;      // friends who play are read again, and the lines made, this often
constexpr int kScanPerTick = 2;          // friends looked at per frame in between (two Steam calls each)
constexpr double kSearchEvery = 30.0;    // the two lobby searches
constexpr double kSearchEveryOpen = 10.0;  // ... while the settings are open
constexpr double kSearchKeep = 100.0;    // a search's findings stand this long without a newer answer
constexpr int kSearchMax = 250;
constexpr double kInviteFor = 10 * 60.0; // an invitation stands this long
constexpr double kNoticeGap = 15 * 60.0; // a friend is announced no more often than this

// A friend whose game runs the mod: the lobby of the world they are in (0: none), by either way.
struct Friend {
    uint64_t id = 0;
    std::string name;
    uint64_t lobby = 0;
    // A test's stand-in carries its world's facts itself (a real friend's come from the lobby's data).
    bool fake = false;
    session::FriendLobby facts;
};

enum class State {
    Invites,       // invited us: A joins
    Join,          // in a world we may enter: A joins
    NeedsPassword, // in a world that asks for its password
    FreePlay,      // in the free play world
    OtherVersion,  // their game and ours do not play together
    InWorld,       // in a world whose facts have not come yet
    CanInvite,     // in no world, and we host one: A invites
    OpenInvite,    // in no world, and we could open ours (a password's or a friends-only world): A opens it and invites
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
double g_list_at = -1e9, g_known_at = -1e9, g_publish_at = -1e9, g_search_at = -1e9;
std::map<uint64_t, uint64_t> g_by_words;    // friend -> lobby (0 none), by their words
std::map<uint64_t, uint64_t> g_by_worlds;   // friend -> their world's lobby, by the search for worlds
std::set<uint64_t> g_by_alone;              // friends with an extras-only lobby
double g_worlds_at = -1e9, g_alone_at = -1e9;  // when those searches last answered
std::map<uint64_t, Friend> g_fakes;         // a test's
struct Invite { uint64_t lobby = 0; double at = 0; };
std::map<uint64_t, Invite> g_invites;   // friends who invited us
std::map<uint64_t, double> g_invited;   // friends we invited
uint64_t g_pending_invite = 0;          // the friend to invite once the world we opened for it is open
double g_pending_at = 0;
size_t g_pending_world = 0;             // ... and that world (session::friend_stamp when it was asked for)
std::map<uint64_t, double> g_noticed;   // friends we announced: a world of theirs we can join
std::map<uint64_t, double> g_noticed_idle;  // ... that they play and could be invited (its own count: a friend first
                                            // told of as playing is still announced when they open a world)
std::map<uint64_t, double> g_asked;     // lobbies whose data we asked Steam for
std::map<std::string, std::string> g_published;
std::set<uint64_t> g_logged;            // friends whose finding is in the log
bool g_first_scan_done = false;
// (A search's answer may come after the module is done with; the flag outlives it.)
std::shared_ptr<bool> g_alive = std::make_shared<bool>(true);

// Render thread reads, game thread writes.
std::mutex g_lock;
std::vector<Slot> g_slots;
int g_total = 0;        // friends playing (may be more than the slots)
bool g_ready = false;   // Steam's friends calls are there
// The row chosen on the page (render thread -> game thread), under g_lock: the friend and what the row offered, not
// the row's number (an invitation arriving in between sorts the rows anew).
struct Request {
    bool set = false;
    uint64_t id = 0;
    State state = State::Playing;
};
Request g_request;
// Diagnostics: a test's changes to the game thread's own lists are made by the game thread (tick), under g_lock here.
std::vector<std::function<void()>> g_deferred;
LONG64 g_test_join = 0;    // diagnostics: a lobby to join as if its friend's row had been chosen
// Diagnostics (`friends self 1`): our own account counts as a friend, so that two games of one account on one PC
// (one of each edition) find each other's lobbies.
bool g_test_self = false;

bool friendly(uint64_t host) {
    if (host == steam::self()) return g_test_self;
    return steam::is_friend(host);
}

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
    words[kKeyLobby] = in_world ? std::to_string(w.lobby) : "";
    std::string status = "Prepare to Co-op";
    if (in_world) {
        const char* area = w.map ? knell::area(w.map) : nullptr;
        if (area) status += std::string(": ") + area;
        if (w.players > 1) status += " (" + std::to_string(w.players) + " players)";
    }
    words[kKeyStatus] = status;
    for (const auto& kv : words) {
        auto was = g_published.find(kv.first);
        if (was != g_published.end() && was->second == kv.second) continue;
        steam::set_presence(kv.first.c_str(), kv.second.c_str());
        g_published[kv.first] = kv.second;
    }
}

// ---------------------------------------------------------------- finding friends
// A friend's words. (No look at which app Steam says they play: with the achievements helper beside the game it may
// name Dark Souls itself, and the words say what matters.)
void look_at(uint64_t id) {
    if (steam::friend_app(id) != 0 && steam::friend_presence(id, kKeyMod) == "1") {
        g_by_words[id] = std::strtoull(steam::friend_presence(id, kKeyLobby).c_str(), nullptr, 10);
    } else {
        g_by_words.erase(id);
    }
}

void search() {
    std::weak_ptr<bool> alive = g_alive;
    steam::find_lobbies_background({{"ptdesc", "1"}}, kSearchMax, [alive](std::vector<uint64_t> found) {
        if (alive.expired()) return;
        g_by_worlds.clear();
        g_worlds_at = now();
        for (uint64_t lobby : found) {
            session::FriendLobby l;
            if (session::friend_lobby(lobby, &l) && friendly(l.host)) {
                g_by_worlds[l.host] = lobby;
            }
        }
    });
    steam::find_lobbies_background({{protocol::kLobbyKeyExtras, "1"}}, kSearchMax, [alive](std::vector<uint64_t> found) {
        if (alive.expired()) return;
        g_by_alone.clear();
        g_alone_at = now();
        for (uint64_t lobby : found) {
            session::FriendLobby l;
            if (session::friend_lobby(lobby, &l) && friendly(l.host)) {
                g_by_alone.insert(l.host);
            }
        }
    });
}

// Everyone found, by either way: a world's lobby wins over none, and the friend's own words over a search's.
std::map<uint64_t, Friend> everyone() {
    std::map<uint64_t, Friend> all;
    const double t = now();
    auto take = [&all](uint64_t id, uint64_t lobby) {
        Friend& f = all[id];
        f.id = id;
        if (lobby) f.lobby = lobby;
    };
    if (t - g_alone_at < kSearchKeep) {
        for (uint64_t id : g_by_alone) take(id, 0);
    }
    if (t - g_worlds_at < kSearchKeep) {
        for (const auto& kv : g_by_worlds) take(kv.first, kv.second);
    }
    for (const auto& kv : g_by_words) take(kv.first, kv.second);
    for (auto& kv : all) kv.second.name = steam::persona(kv.first);
    for (const auto& kv : g_fakes) all[kv.first] = kv.second;
    return all;
}

// A world's facts: a stand-in's own, else the lobby's data as Steam has it here (asked for when it has none).
bool facts_of(const Friend& f, session::FriendLobby* out) {
    if (f.fake) {
        *out = f.facts;
        return true;
    }
    if (session::friend_lobby(f.lobby, out)) return true;
    double& asked = g_asked[f.lobby];
    if (now() - asked > 20.0) {
        asked = now();
        steam::request_lobby_data(f.lobby);
    }
    return false;
}

// What choosing this friend's row would do, as things stand.
State state_of(const Friend& f, const session::FriendWorld& mine, bool hosting, session::FriendLobby* facts) {
    *facts = session::FriendLobby{};
    const auto inv = g_invites.find(f.id);
    if (inv != g_invites.end() && (!f.lobby || f.lobby == inv->second.lobby)) {
        if (f.lobby) facts_of(f, facts);
        return State::Invites;
    }
    if (!f.lobby) {
        if (g_invited.count(f.id) || g_pending_invite == f.id) return State::Invited;
        if (hosting && !mine.free) return State::CanInvite;
        return session::can_open_for_friend() ? State::OpenInvite : State::Playing;
    }
    if (!facts_of(f, facts)) return State::InWorld;
    if (!facts->compatible) return State::OtherVersion;
    if (facts->free) return State::FreePlay;
    // The world's host decides: where it lets friends in, its own Steam friends come in, and the Steam friends of
    // the co-op players in it (this friend is one: the host asks them when we knock); so does its password's holder,
    // and anyone it invited.
    if (facts->lets_friends) return State::Join;
    if (!facts->key.empty() && facts->key == mine.key) return State::Join;
    if (g_invites.count(facts->host)) return State::Invites;
    return State::NeedsPassword;
}

int rank(State s) {
    switch (s) {
        case State::Invites: return 0;
        case State::Join: return 1;
        case State::CanInvite: return 2;
        case State::OpenInvite: return 2;
        case State::Invited: return 3;
        case State::NeedsPassword: return 4;
        case State::InWorld: return 5;
        case State::FreePlay: return 6;
        case State::Playing: return 7;
        default: return 8;
    }
}

void rebuild(const std::map<uint64_t, Friend>& all) {
    session::FriendWorld mine;
    const bool in_world = session::friend_world(&mine);
    const bool hosting = in_world && mine.hosting;
    std::vector<Slot> slots;
    for (const auto& kv : all) {
        const Friend& f = kv.second;
        // (A friend in the world we are in ourselves needs no line.)
        if (in_world && f.lobby && f.lobby == mine.lobby) continue;
        Slot s;
        session::FriendLobby facts;
        s.id = f.id;
        s.name = text::widen(f.name);
        s.state = state_of(f, mine, hosting, &facts);
        s.lobby = s.state == State::Invites && g_invites.count(f.id) ? g_invites[f.id].lobby : f.lobby;
        s.map = facts.map;
        s.players = facts.players;
        s.guest = facts.host && facts.host != f.id;
        if (s.guest) s.host = text::widen(steam::persona(facts.host));
        slots.push_back(std::move(s));
        if (g_logged.insert(f.id).second) {
            LOG_INFO("[coop] Friends: %s is playing Prepare to Co-op%s", f.name.c_str(), f.lobby ? ", in a world" : "");
        }
    }
    for (auto it = g_logged.begin(); it != g_logged.end();) {
        if (all.count(*it)) {
            ++it;
        } else {
            LOG_INFO("[coop] Friends: %s is no longer seen playing", steam::persona(*it).c_str());
            it = g_logged.erase(it);
        }
    }
    // An invitation from a friend not found either way still shows.
    for (const auto& kv : g_invites) {
        if (all.count(kv.first)) continue;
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

constexpr const wchar_t* kMsgHowToJoin = TR(L"To join: the Co-op settings (F1, or Y in the start menu), then their name");

// Said once for a friend (and again only after a while). A host hears of a friend who plays alone and could be
// invited; a player standing in their own world hears of a friend whose world they could enter now. `entry`: the
// notice on entering the game, where a friend in any other state is named too (entry_notice). Returns the friends
// it found something to say of, said now or a while ago.
int notices(const std::map<uint64_t, Friend>& all, bool entry) {
    session::FriendWorld mine;
    const bool hosting = session::friend_world(&mine) && mine.hosting;
    if (!hosting && !session::can_join_friend()) return 0;
    const double t = now();
    int found = 0;
    for (const auto& kv : all) {
        const Friend& f = kv.second;
        if (hosting && f.lobby && f.lobby == mine.lobby) continue;  // here with us already
        // ... or on the way in: their words name our world only once they stand in it.
        const auto& peers = session::peers();
        if (std::any_of(peers.begin(), peers.end(), [&](const session::PeerInfo& p) { return p.id == f.id; })) continue;
        session::FriendLobby facts;
        const State state = state_of(f, mine, hosting, &facts);
        const bool invite = state == State::CanInvite || state == State::OpenInvite;
        const bool join = state == State::Join || state == State::Invites;
        if (!invite && !join && !entry) continue;
        ++found;
        // (a friend told of as playing is still announced when they open a world: its own count)
        std::map<uint64_t, double>& noticed = join ? g_noticed : g_noticed_idle;
        auto told = noticed.find(f.id);
        if (told != noticed.end() && t - told->second < kNoticeGap) continue;
        noticed[f.id] = t;
        const std::wstring name = text::widen(f.name);
        if (invite) {
            session::tell(fmt(TR(L"Your friend {} is playing: invite them from the Co-op settings"), name));
            continue;
        }
        if (!join) {
            session::tell(fmt(TR(L"Your friend {} is playing Prepare to Co-op"), name));
            continue;
        }
        const std::wstring area = facts.map && knell::area(facts.map) ? text::widen(knell::area(facts.map)) : L"";
        session::tell(area.empty() ? fmt(TR(L"Your friend {} opened a world"), name)
                                   : fmt(fmt(TR(L"Your friend {} is playing in {}"), name).c_str(), area));
        session::tell(kMsgHowToJoin);
    }
    return found;
}

}  // namespace

bool entry_notice() {
    if (!g_on || !g_started) return false;
    const std::map<uint64_t, Friend> all = everyone();
    if (all.empty()) return false;
    // More than a few: one line for all of them (each would be told of in turn otherwise).
    if (all.size() > 2) {
        const double t = now();
        // Each counts as told in the state they are in now: one who opens a world later is still announced.
        session::FriendWorld mine;
        const bool hosting = session::friend_world(&mine) && mine.hosting;
        for (const auto& kv : all) {
            session::FriendLobby facts;
            const State state = state_of(kv.second, mine, hosting, &facts);
            const bool join = state == State::Join || state == State::Invites;
            (join ? g_noticed : g_noticed_idle)[kv.first] = t;
        }
        session::tell(fmt(TR(L"{} of your friends are playing: see the Co-op settings (F1, or Y in the start menu)"),
                          std::to_wstring(all.size())));
        return true;
    }
    return notices(all, true) > 0;
}

// The friends have all been looked at once since the game started (true also when the list is off or cannot be read).
bool scanned() { return !g_on || (g_started && g_first_scan_done); }

bool vouches(unsigned long long id) { return g_on && g_started && id != 0 && steam::is_friend(id); }

namespace {

void handle_request() {
    if (const LONG64 lobby = InterlockedExchange64(&g_test_join, 0)) {
        session::join_friend(static_cast<uint64_t>(lobby), steam::self());
    }
    Slot s;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_request.set) return;
        const Request r = g_request;
        g_request = Request{};
        bool found = false;
        for (const Slot& have : g_slots) {
            if (have.id != r.id || have.state != r.state) continue;
            s = have;
            found = true;
            break;
        }
        if (!found) return;  // (the row is no longer what was chosen)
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
            // The invitation goes only with a join that began: a refused one (in a session, no character, the Eye of
            // Death's wait) leaves it for the next press, as join_invited and join_best do.
            if (session::join_friend(s.lobby, s.id)) g_invites.erase(s.id);
            break;
        case State::CanInvite:
            LOG_INFO("[coop] Friends: the player chose %s (invite)", name);
            if (g_fakes.count(s.id) || session::invite_friend(s.id)) g_invited[s.id] = now();
            break;
        case State::OpenInvite:
            LOG_INFO("[coop] Friends: the player chose %s (open our world and invite)", name);
            if (!session::can_open_for_friend()) break;
            g_pending_invite = s.id;
            g_pending_at = now();
            g_pending_world = session::friend_stamp();
            session::host();
            break;
        default:
            break;
    }
    rebuild(everyone());
}

// The world opened for a friend is open: the invitation goes out. (Given up after a while, as when the world did not
// open.)
void pending_invite() {
    if (!g_pending_invite) return;
    session::FriendWorld mine;
    if (session::friend_stamp() != g_pending_world) {
        // "Who can join" or the password changed since: the world that opens is not the one this friend was chosen for.
        LOG_INFO("[coop] Friends: who can join changed before our world opened; %s is not invited",
                 steam::persona(g_pending_invite).c_str());
        g_pending_invite = 0;
    } else if (session::friend_world(&mine) && mine.hosting) {
        if (g_fakes.count(g_pending_invite) || session::invite_friend(g_pending_invite)) g_invited[g_pending_invite] = now();
        g_pending_invite = 0;
    } else if (now() - g_pending_at > 1.0 && session::can_open_for_friend()) {
        // (We are in no session again: the world did not open.)
        LOG_INFO("[coop] Friends: our world did not open; %s is not invited", steam::persona(g_pending_invite).c_str());
        g_pending_invite = 0;
    } else if (now() - g_pending_at > 30.0) {
        LOG_INFO("[coop] Friends: our world did not open in time; %s is not invited",
                 steam::persona(g_pending_invite).c_str());
        g_pending_invite = 0;
    }
}

void on_invite(uint64_t from, uint64_t lobby) {
    if (!g_on || !from || !lobby) return;
    session::FriendWorld mine;
    if (session::friend_world(&mine) && mine.lobby == lobby) return;  // (already there)
    const bool fresh = !g_invites.count(from) || g_invites[from].lobby != lobby;
    g_invites[from] = Invite{lobby, now()};
    steam::request_lobby_data(lobby);
    rebuild(everyone());
    if (!fresh) return;
    session::tell(fmt(TR(L"{} invites you to their world"), text::widen(steam::persona(from))));
    session::tell(kMsgHowToJoin);
}

// The player's own "join" in Steam (an accepted invitation): the same as choosing the row.
void on_join_request(uint64_t from, uint64_t lobby) {
    if (!g_on || !lobby) return;
    LOG_INFO("[coop] Friends: Steam passes on the player's wish to join %s", steam::persona(from).c_str());
    const bool can = session::can_join_friend();
    // (Not possible now: it stays listed as an invitation, to be chosen once the player can.)
    if (!can) g_invites[from] = Invite{lobby, now()};
    session::join_friend(lobby, from);
    if (!can) rebuild(everyone());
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
        if (g_list.empty()) g_first_scan_done = true;  // (no friends: nothing to look at)
        if (g_cursor >= g_list.size()) g_cursor = 0;
    }
    // The lobby searches, not while a search or a join of the player's own is under way (one queue serves all).
    if (t - g_search_at >= (settingspage_is_open() ? kSearchEveryOpen : kSearchEvery) && session::friends_may_search()) {
        g_search_at = t;
        search();
    }
    // The friends' words: the whole list a few friends a frame, the ones who play more often.
    for (int i = 0; i < kScanPerTick && !g_list.empty(); ++i) {
        if (g_cursor >= g_list.size()) {
            g_cursor = 0;
            if (!g_first_scan_done) {
                g_first_scan_done = true;
                LOG_INFO("[coop] Friends: %zu Steam friends looked at, %zu with a game that left word of Prepare to "
                         "Co-op", g_list.size(), g_by_words.size());
            }
        }
        look_at(g_list[g_cursor++]);
    }
    {
        std::vector<std::function<void()>> deferred;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            deferred.swap(g_deferred);
        }
        for (auto& fn : deferred) fn();
    }
    handle_request();
    pending_invite();
    if (session::take_friend_fallback()) join_best();
    if (t - g_known_at >= kKnownEvery) {
        g_known_at = t;
        std::vector<uint64_t> ids;
        for (const auto& kv : g_by_words) ids.push_back(kv.first);
        for (uint64_t id : ids) look_at(id);
        for (auto it = g_invites.begin(); it != g_invites.end();) {
            it = t - it->second.at > kInviteFor ? g_invites.erase(it) : std::next(it);
        }
        for (auto it = g_invited.begin(); it != g_invited.end();) {
            it = t - it->second > kInviteFor ? g_invited.erase(it) : std::next(it);
        }
        for (auto it = g_asked.begin(); it != g_asked.end();) {
            it = t - it->second > 120.0 ? g_asked.erase(it) : std::next(it);
        }
        const std::map<uint64_t, Friend> all = everyone();
        rebuild(all);
        notices(all, false);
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
        case State::InWorld: put(out, size, tr(L"in a world")); break;
        case State::CanInvite: put(out, size, tr(L"A / Enter: invite to your world")); break;
        case State::OpenInvite: put(out, size, tr(L"A / Enter: open your world and invite")); break;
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
            text = tr(L"This friend invited you to their world. A or Enter joins it now, as the Pilgrim's Lantern does: "
                      L"you arrive at the host's last bonfire, in your own body. No password is needed.");
            break;
        case State::Join:
            text = s.guest ? fmt(tr(L"This friend is in {}'s world. "), s.host) : std::wstring();
            text += tr(L"A or Enter joins this world now, as the Pilgrim's Lantern does: you arrive at the host's last "
                       L"bonfire, in your own body. No password is needed.");
            break;
        case State::NeedsPassword:
            text = s.guest ? fmt(tr(L"This friend is in {}'s world. "), s.host) : std::wstring();
            text += tr(L"Its host lets in players with its password only. Ask for the password, or ask the host to "
                       L"invite you or to turn on \"Friends join without the password\".");
            break;
        case State::FreePlay:
            text = tr(L"This friend is in the free play world, where nothing is saved. To go there too, set \"Who can "
                      L"join\" to Free play and use the Pilgrim's Lantern.");
            break;
        case State::OtherVersion:
            text = tr(L"This friend's Prepare to Co-op speaks another version of the co-op: update both games to play "
                      L"together.");
            break;
        case State::InWorld:
            text = tr(L"This friend is in a world. What it is and whether you can join shows here in a moment.");
            break;
        case State::CanInvite:
            text = tr(L"A or Enter invites this friend to your world. Their game tells them at once, and they join "
                      L"from their own Co-op settings without the password.");
            break;
        case State::OpenInvite:
            text = tr(L"A or Enter opens your world, as the Hearth Bell does, and invites this friend to it. Their "
                      L"game tells them at once, and they join from their own Co-op settings without the password.");
            break;
        case State::Invited:
            text = tr(L"You invited this friend. They join from their own Co-op settings; the invitation stands while "
                      L"your world is open.");
            break;
        default:
            text = tr(L"This friend is playing in their own world. To invite them, set \"Who can join\" to Friends / "
                      L"Password and choose this line again, or wait for them to open their world.");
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
        if (state != State::Invites && state != State::Join && state != State::CanInvite && state != State::OpenInvite) {
            return;
        }
        g_request.set = true;
        g_request.id = g_slots[slot].id;
        g_request.state = state;
    }
    // A join is watched in the game, not on the page.
    if (state == State::Invites || state == State::Join) settingspage_set_open(false);
}

// The friend whose world we would enter: one who invited us before one whose world lets us in.
static const Friend* best_world(const std::map<uint64_t, Friend>& all, uint64_t* lobby) {
    session::FriendWorld mine;
    session::friend_world(&mine);
    const Friend* best = nullptr;
    State best_state = State::Playing;
    for (const auto& kv : all) {
        session::FriendLobby facts;
        const State state = state_of(kv.second, mine, false, &facts);
        if (state != State::Invites && state != State::Join) continue;
        if (best && rank(state) >= rank(best_state)) continue;
        best = &kv.second;
        best_state = state;
        *lobby = state == State::Invites && g_invites.count(kv.first) ? g_invites[kv.first].lobby : kv.second.lobby;
    }
    return best;
}

// An invitation, the latest: also one from a friend found neither by a search nor by their words yet (the page lists
// those too, rebuild).
bool join_invited() {
    if (!g_on || !g_started || !session::can_join_friend()) return false;
    const std::pair<const uint64_t, Invite>* latest = nullptr;
    for (const auto& kv : g_invites) {
        if (g_fakes.count(kv.first)) continue;
        if (!latest || kv.second.at > latest->second.at) latest = &kv;
    }
    if (!latest) return false;
    const uint64_t who = latest->first, lobby = latest->second.lobby;
    LOG_INFO("[coop] Friends: the Pilgrim's Lantern takes %s's invitation", steam::persona(who).c_str());
    // A refused join (our world must stay open) keeps the invitation for the next press; the lantern has had its answer
    // either way, and looks no further on this one.
    if (session::join_friend(lobby, who)) g_invites.erase(who);
    return true;
}

bool joinable() {
    if (!g_on || !g_started) return false;
    const std::map<uint64_t, Friend> all = everyone();
    uint64_t lobby = 0;
    const Friend* best = best_world(all, &lobby);
    return best && !best->fake;
}

int open_to_us(std::wstring* first, std::set<uint64_t>* lobbies) {
    if (!g_on || !g_started) return 0;
    session::FriendWorld mine;
    session::friend_world(&mine);
    int n = 0;
    for (const auto& kv : everyone()) {
        session::FriendLobby facts;
        const State state = state_of(kv.second, mine, false, &facts);
        if ((state != State::Invites && state != State::Join) || !kv.second.lobby) continue;
        if (++n == 1) *first = text::widen(kv.second.name);
        lobbies->insert(kv.second.lobby);
    }
    return n;
}

const wchar_t* how_to_join() { return kMsgHowToJoin; }

void join_best() {
    if (!g_on) {
        session::tell(TR(L"The friends list is off (ShowFriends): no friend's world can be found"));
        return;
    }
    if (join_invited()) return;
    const std::map<uint64_t, Friend> all = everyone();
    uint64_t lobby = 0;
    const Friend* best = best_world(all, &lobby);
    if (!best || best->fake) {
        LOG_INFO("[coop] Friends: the Pilgrim's Lantern found no friend's world we may enter (%zu friend(s) seen playing)",
                 all.size());
        session::tell(TR(L"No friend's world is open to you right now"));
        session::tell(TR(L"Your friends who play are listed in the Co-op settings (F1, or Y in the start menu)"));
        session::tell_what_is_open();
        return;
    }
    if (session::join_friend(lobby, best->id)) g_invites.erase(best->id);
}

// ---------------------------------------------------------------- diagnostics
// `friends`: what the game sees. `friends fake NAME KIND [MAP_HEX]`: a stand-in friend for a test on one PC
// (KIND: idle, friends, password, samekey, free, old, invite); `friends clear`; `friends choose N`: A on line N;
// `friends own`: our own words read back from Steam; `friends join LOBBY`: a join straight to that lobby;
// `friends self 1`: our own account counts as a friend (two games of one account on one PC).
bool remote(const char* line, char* reply, size_t size) {
    char cmd[32] = "", a[64] = "", b[32] = "", c[32] = "", d[32] = "";
    const int n = std::sscanf(line, "%31s %63s %31s %31s %31s", cmd, a, b, c, d);
    if (n < 1 || std::strcmp(cmd, "friends") != 0) return false;
    // (The game thread's lists are changed by the game thread: g_deferred. The answer's counts are read here as they
    // are; a torn count costs one wrong number of a diagnostics answer.)
    if (n >= 2 && std::strcmp(a, "clear") == 0) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_deferred.push_back([] {
            for (const auto& kv : g_fakes) g_invites.erase(kv.first);
            g_fakes.clear();
        });
        std::snprintf(reply, size, "stand-in friends cleared");
        return true;
    }
    if (n >= 3 && std::strcmp(a, "choose") == 0) {
        slot_action(std::atoi(b));
        std::snprintf(reply, size, "line %d chosen", std::atoi(b));
        return true;
    }
    if (n >= 3 && std::strcmp(a, "self") == 0) {
        g_test_self = std::atoi(b) != 0;
        std::snprintf(reply, size, "our own account %s as a friend", g_test_self ? "counts" : "does not count");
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
        for (const char* k : {kKeyMod, kKeyLobby, kKeyStatus}) {
            out += std::string(" ") + k + "=[" + steam::friend_presence(steam::self(), k) + "]";
        }
        out += "; Steam says we play app " + std::to_string(steam::friend_app(steam::self()));
        std::snprintf(reply, size, "%s", out.c_str());
        return true;
    }
    if (n >= 4 && std::strcmp(a, "fake") == 0) {
        session::FriendWorld mine;
        session::friend_world(&mine);
        static LONG made = 0;
        Friend f;
        f.fake = true;
        f.id = 0x0110000100000000ull + 0x900000 + static_cast<uint64_t>(InterlockedIncrement(&made));
        f.name = b;
        const std::string kind = c;
        if (kind != "idle" && kind != "invite") {
            f.lobby = kind == "here" ? mine.lobby : 0x0186000000000000ull + f.id;
            f.facts.host = f.id;
            f.facts.world = true;
            f.facts.map = n >= 5 ? static_cast<int>(std::strtoul(d, nullptr, 16)) : 0x0A010000;
            f.facts.players = 2;
            f.facts.free = kind == "free";
            f.facts.lets_friends = kind == "friends" || kind == "here";
            f.facts.key = kind == "samekey" ? mine.key : "0000000000000000";
            f.facts.compatible = kind != "old";
        }
        {
            const bool invite = kind == "invite";
            std::lock_guard<std::mutex> lock(g_lock);
            g_deferred.push_back([f, invite] {
                g_fakes[f.id] = f;
                if (invite) g_invites[f.id] = Invite{0x0186000000000000ull + f.id, now()};
            });
        }
        std::snprintf(reply, size, "stand-in friend %s (%s) added", b, c);
        return true;
    }
    std::string out;
    char row[256];
    std::snprintf(row, sizeof(row), "on %d, ready %d, list %zu; found by words %zu, by world lobbies %zu (%.0f s ago), "
                  "by lone lobbies %zu (%.0f s ago); stand-ins %zu, invitations %zu; lines:", g_on ? 1 : 0,
                  g_ready ? 1 : 0, g_list.size(), g_by_words.size(), g_by_worlds.size(), now() - g_worlds_at,
                  g_by_alone.size(), now() - g_alone_at, g_fakes.size(), g_invites.size());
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
