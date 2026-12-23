// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

// 3.5.0, Steam friends in the game. Until now two friends met by agreeing on a password outside the game and typing it
// in; this module lets them meet from the Co-op settings alone:
//   - the Steam friends who are playing Prepare to Co-op now are listed there, with where they are;
//   - choosing a friend who is in a world joins it, straight to its lobby and without the password: the host lets its
//     Steam friends in (FriendsJoin, on by default) and anyone it invited;
//   - a host chooses a friend who is in no world to invite them (a player with a world of their own to open, by
//     password or "Friends only", opens it with the same press); the invited game says so at once and lists the
//     invitation first;
//   - a friend opening a world is announced once to a player who could join it.
// How games see each other: each game leaves a few words for its Steam friends in the same app ("rich presence":
// that it runs the mod, its world's lobby, host, area and player count), and reads its friends'. Nothing goes through
// any server of ours, and only Steam friends can read it. ShowFriends = false: nothing is left, read or listed.
// Both editions share this file's code, and see each other (both run as the same Steam app).
namespace coop::friends {

constexpr int kSlots = 6;  // friends listed at once

void start(bool on);
void tick();  // the co-op tick (game thread)
// The Pilgrim's Lantern with "Who can join" on Friends only: joins the world of a friend who invited us, else of the
// first friend whose world we may enter; says so when there is none. Game thread.
void join_best();
// The lantern in any mode but free play: an invitation, the latest, is taken first (false: there is none). Game thread.
bool join_invited();
// A friend's world is open to us now (session's password search goes on to it when it finds no world). Game thread.
bool joinable();
// How many Steam friends are in a world open to us now, the first one's name, and those worlds' lobbies (3.8.0: a join
// that found no world names them). 0 with the list off. Game thread.
int open_to_us(std::wstring* first, std::set<uint64_t>* lobbies);
const wchar_t* how_to_join();  // the line that says how to join one, in English
// The notice on entering the game (session's world_notice_say): with friends playing, they are what is said, and true
// comes back (also when they were said a moment ago); false with none, and the open worlds are said. Game thread.
bool entry_notice();
// Whether entry_notice can know yet: the friends list has been read through once (or is off).
bool scanned();
// A host asked whether this player is a Steam friend of ours (friends of friends; kFriendAsk). Game thread.
bool vouches(unsigned long long id);

// The Co-op page's lines (SettingsMenuRow). The summary line is always there; a friend's line while there is one.
void row_summary(wchar_t* out, int size);
void help_summary(wchar_t* out, int size);
bool slot_shown(int slot);
void slot_label(int slot, wchar_t* out, int size);
void slot_value(int slot, wchar_t* out, int size);
void slot_help(int slot, wchar_t* out, int size);
void slot_action(int slot);
template <int N> bool shown() { return slot_shown(N); }
template <int N> void label(wchar_t* out, int size) { slot_label(N, out, size); }
template <int N> void value(wchar_t* out, int size) { slot_value(N, out, size); }
template <int N> void help(wchar_t* out, int size) { slot_help(N, out, size); }
template <int N> void action() { slot_action(N); }

// Diagnostics (RemoteControl `friends ...`): what the game sees, and stand-in friends for a test on one PC.
bool remote(const char* line, char* reply, size_t size);

}  // namespace coop::friends
