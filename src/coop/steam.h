// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// Steam for the seamless co-op module, through PTDE's own steam_api.dll (SteamMatchMaking009,
// SteamNetworking005). The module keeps its own invisible lobby for finding the session and talks to the
// other players on a private peer-to-peer channel; the game's session uses its own lobby and channels 0/1.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace coop::steam {

constexpr int kChannel = 9;  // the game reads channels 0 and 1

// Before the game initialises Steam (DllMain): run as `app_id`, and get a per-frame tick on the game thread
// (right after the game's SteamAPI_RunCallbacks). A non-empty `game_tag` limits the game's own lobbies
// (sessions, signs, invasions, messages) to players with the same tag.
bool install_early(uint32_t app_id, void (*tick)(), const std::string& game_tag, bool game_net_log);
// LinkUnmoddedGames: some of the game's own searches for the players it links with go out without our tag, so our game
// links with unmodded PTDE games on Spacewar too (they could already link with us). `links` gives how many games the
// game is linked with now (the untagged searches stop at 15 of the 20, keeping room for Prepare to Co-op players).
void set_link_unmodded(bool on, int (*links)());
bool link_unmodded();
// The low halves (lobby key 2000000f) of games holding many lobbies, left out of the untagged searches (netlog.cpp's
// count finds them).
void set_flooding_games(const std::vector<std::string>& low_halves);
// After SteamAPI_Init: interfaces and callbacks. Safe to call every frame; true once ready.
bool ready();
uint32_t app_id();
uint64_t self();
std::string persona(uint64_t id);

// 3.5.0, Steam friends (friends.cpp). Steam's friends of the player, what they play, and the words games of one
// app leave for their friends to read ("rich presence"). All on the game thread.
bool friends_ready();                     // the calls below are there (PTDE: the game's own steam_api.dll)
std::vector<uint64_t> friends();          // the player's Steam friends
bool is_friend(uint64_t id);
uint32_t friend_app(uint64_t id);         // the app a friend plays now (480 while Prepare to Co-op runs); 0: none
void set_presence(const char* key, const char* value);  // ours, for our friends in this app ("" removes the key)
void clear_presence();
std::string friend_presence(uint64_t id, const char* key);
bool invite_to_lobby(uint64_t lobby, uint64_t id);      // Steam's invitation to a lobby we are in
void request_lobby_data(uint64_t lobby);                // of a lobby no search of ours found; it comes later
// A friend invited us to a lobby (told at once, while the game runs).
void on_lobby_invite(std::function<void(uint64_t from, uint64_t lobby)> fn);
// The player accepted an invitation in Steam, or chose "Join game" on a friend there (lobby from our "connect" word).
void on_join_request(std::function<void(uint64_t from, uint64_t lobby)> fn);
// Opens a web page in the Steam overlay's browser, over the game (ISteamFriends::ActivateGameOverlayToWebPage). False
// when Steam's friends interface is not there; whether the overlay then shows is Steam's (it can be switched off).
// modal: the page alone in the overlay, closed with it (one page, not a new tab each time). Only for an overlay that
// is ours: asked of Steam's own window (the game started by Steam as itself, no helper), a modal page once closed
// did not open again (the user, 2026-12-12), so that request is made without it.
bool open_web(const char* url, bool modal = true);
// The SteamGameId the game was started with (0: none, the game started alone), before we set Spacewar's.
uint64_t given_game_id();
// Steam's clock (Unix seconds), the same in every game; 0 when Steam cannot say.
uint32_t server_time();

// Lobbies. Results arrive on the game thread from inside SteamAPI_RunCallbacks.
using LobbyResult = std::function<void(bool ok, uint64_t lobby)>;
void create_lobby(int max_members, LobbyResult done);
// `not_equal`: keys whose value must differ; a lobby without the key does not pass (Steam, 2026-11-26). Steam returns
// at most 50.
// 3.5.0: a search nobody waits for (the friends list's). Taken only while no other search is queued or out, and
// taken out again, unanswered, as soon as any other search is asked for. false: not now.
bool find_lobbies_background(const std::vector<std::pair<std::string, std::string>>& equal, int max_results,
                             std::function<void(std::vector<uint64_t>)> done);
void find_lobbies_except(const std::vector<std::pair<std::string, std::string>>& equal,
                         const std::vector<std::pair<std::string, std::string>>& not_equal, int max_results,
                         std::function<void(std::vector<uint64_t>)> done);
// find_lobbies, and `lost` is called instead of `done` when Steam leaves the search unanswered (it is dropped after
// 6 s out, and `done` then never comes).
void find_lobbies_or_lost(const std::vector<std::pair<std::string, std::string>>& equal, int max_results,
                          std::function<void(std::vector<uint64_t>)> done, std::function<void()> lost);
void find_lobbies(const std::vector<std::pair<std::string, std::string>>& equal, int max_results,
                  std::function<void(std::vector<uint64_t>)> done);
void join_lobby(uint64_t lobby, LobbyResult done);
void leave_lobby(uint64_t lobby);
bool set_lobby_data(uint64_t lobby, const char* key, const char* value);
// Our own lobby's data against what we last wrote into it: what is no longer there is written again (steam.cpp). Returns how
// many entries that were. Once a second, as the lobby's host.
int mend_lobby_data(uint64_t lobby);
// Test: an entry changed behind mend_lobby_data's back, as if Steam had lost our newest one.
bool test_lose_lobby_data(uint64_t lobby, const char* key, const char* value);
std::string lobby_data(uint64_t lobby, const char* key);
// Every key and value of a lobby (one from a search result, or one we are in).
std::vector<std::pair<std::string, std::string>> lobby_all_data(uint64_t lobby);
void set_lobby_joinable(uint64_t lobby, bool joinable);
uint64_t lobby_owner(uint64_t lobby);
std::vector<uint64_t> lobby_members(uint64_t lobby);
// We are among `lobby`'s members. A lost connection to Steam takes us out of every lobby, and Steam deletes a lobby
// its last member left.
bool in_lobby(uint64_t lobby);
// The connection to Steam's servers: false from Steam's word that it is lost until it is back. reconnects() counts
// the returns.
bool online();
int reconnects();

// Called when someone enters (true) or leaves (false) a lobby we are in.
void on_lobby_member(std::function<void(uint64_t lobby, uint64_t user, bool entered)> fn);

// Peer to peer on kChannel.
bool send(uint64_t to, const void* data, uint32_t size, bool reliable);
void poll(const std::function<void(uint64_t from, const uint8_t* data, uint32_t size)>& fn);
void accept(uint64_t peer);  // let `peer` open a P2P session with us
// Asked for a session request from a player not accepted yet: true lets them in at once (a lobby member whose entry
// Steam has not told us of yet).
void set_accept_check(std::function<bool(uint64_t peer)> fn);
// Told of each session request left waiting (not let in when it came).
void on_request_waits(std::function<void(uint64_t peer)> fn);
// The session requests left waiting in the last 30 s, checked again (set_accept_check): those it lets in now are
// accepted (a game linked with ours for the online extras that a newer link search found).
void accept_waiting();
void close(uint64_t peer);
void on_p2p_failed(std::function<void(uint64_t peer, int error)> fn);

}  // namespace coop::steam
