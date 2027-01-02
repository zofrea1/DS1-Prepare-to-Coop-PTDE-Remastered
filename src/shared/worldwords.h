// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// What kind of world a player opens: the question before it, and the line once it is open. The same words in every edition.
// The user, 2027-01-01: several open worlds stood side by side, each opened by somebody who knew of no other. So the question
// says that anyone may join, how many open worlds there are, and how to join one of them instead.

#include "lang.h"

#include <set>
#include <string>

namespace coop::worldwords {

enum class Kind { Open, Free, Friends, Password, PasswordFriends };

constexpr const wchar_t* kOpenedOpen = TR(L"You opened an open world: anyone may join. Your progress is saved");
constexpr const wchar_t* kOpenedFree = TR(L"You opened the free play world: anyone may join. Nothing done here is saved");
constexpr const wchar_t* kOpenedFriends = TR(L"You opened a friends only world: your Steam friends may join");
constexpr const wchar_t* kOpenedPassword = TR(L"You opened a password world: players with the password may join");
constexpr const wchar_t* kOpenedPasswordFriends =
    TR(L"You opened a password world: your Steam friends and players with the password may join");

// Said by the Pilgrim's Lantern (lanternorder.h).
constexpr const wchar_t* kBackToLeft = TR(L"No other open world can take you right now: back to the one you left");
constexpr const wchar_t* kBackToFirst = TR(L"You have been to every open world with room: back to the one you left longest ago");

inline const wchar_t* opened(Kind kind) {
    switch (kind) {
        case Kind::Free: return kOpenedFree;
        case Kind::Friends: return kOpenedFriends;
        case Kind::Password: return kOpenedPassword;
        case Kind::PasswordFriends: return kOpenedPasswordFriends;
        default: return kOpenedOpen;
    }
}

// The open worlds of our version and the players in them. Not known: Steam has not answered, or long ago: nothing is said of them.
struct Count {
    bool known = false;
    int worlds = 0, players = 0;
};

inline std::wstring with(const wchar_t* pattern, const Count& c) {
    std::wstring s(tr(pattern));
    for (const int n : {c.worlds, c.players}) {
        const size_t at = s.find(L"{}");
        if (at != std::wstring::npos) s.replace(at, 2, std::to_wstring(n));
    }
    return s;
}

// The games' yes/no box shows three lines and no fourth (seen in Elden Ring, 2027-01-01), and Dark Souls 1's
// holds about 60 letters in a line, Dark Souls III's 70.
inline std::wstring counted(const Count& c) {
    return with(TR(L"Open worlds now: {}. Players in them: {}."), c);
}

inline std::wstring ask_open(const Count& c) {
    if (c.known && c.worlds > 0) {
        return std::wstring(tr(L"Create an open world? Anyone may join.")) + L"\n" + counted(c) + L"\n" +
               tr(L"To join one instead, use the Pilgrim's Lantern.");
    }
    std::wstring s = tr(L"Create an open world?\nAnyone may join, and your progress is saved.");
    return c.known ? s + L"\n" + tr(L"No other open world is up right now.") : s;
}

// Asked when a search has just found no free play world, or none with room (`full`), and the player has read so.
inline std::wstring ask_free(const Count& c, bool full) {
    std::wstring s = tr(L"Create the free play world?\nAnyone may join, and nothing done there is saved.");
    s += L"\n";
    if (c.known && c.worlds > 0) return s + counted(c);
    return s + (full ? tr(L"The free play world is full right now.") : tr(L"No free play world is open right now."));
}

// What is asked before a world is opened to everyone, if anything is.
struct Question {
    enum What { None, Open, Free } what = None;
    bool full = false;
    Count count;
};
inline std::wstring words(const Question& q) {
    return q.what == Question::Open ? ask_open(q.count) : q.what == Question::Free ? ask_free(q.count, q.full) : std::wstring();
}

// The game holds on to the address of a text it was given: each is made once and stays.
inline const wchar_t* kept(const std::wstring& text) {
    static std::set<std::wstring> all;
    return all.insert(text).first->c_str();
}

}  // namespace coop::worldwords
