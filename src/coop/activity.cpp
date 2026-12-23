// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "activity.h"
#include "lang.h"

#include "achievements.h"
#include "achievements_ipc.h"

#include "log.h"
#include "settingspage.h"
#include "steam.h"
#include "version.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace coop::activity {

namespace {

// The activity page's own numbers (zors.dev/ptc, ptc-stats: the census writes data/latest.json every minute; counts
// only, no names). Read with a plain GET; nothing is sent but the request.
constexpr wchar_t kHost[] = L"zors.dev";
constexpr wchar_t kPath[] = L"/ptc/data/latest.json";
constexpr char kPage[] = "https://zors.dev/ptc/?view=game";
constexpr DWORD kTimeoutMs = 6000;
constexpr size_t kMaxBody = 512 * 1024;
constexpr ULONGLONG kEveryMs = 60 * 1000;  // while the settings are open (the census's own pace)

struct Group {
    int worlds = 0, players = 0;
    std::string areas;  // "Undead Burg 3, Anor Londo 2": players by area, most first
};
struct Numbers {
    bool have = false;  // an answer was read
    bool failed = false;  // the last request failed
    std::string why;
    int online = 0;     // players with the mod running, both games
    int ptde = 0, dsr = 0;
    int worlds = 0, in_worlds = 0, invaders = 0, bosses = 0;
    Group open, free, pass;  // no password and saved; free play; a password
    SYSTEMTIME at{};         // local time of the answer
};

std::mutex g_lock;
Numbers g_numbers;
bool g_on = false;
bool g_overlay = false;  // the Steam overlay has a browser for the page
bool g_by_helper = false;  // the overlay is the real game's: the achievements helper asks for the page (start)
HANDLE g_wake = nullptr;
ULONGLONG g_asked_at = 0;

bool fetch(std::string* body, std::string* why) {
    wchar_t agent[64];
    _snwprintf_s(agent, _TRUNCATE, L"Prepare-to-Coop/%hs", PREPARE_TO_COOP_VERSION);
    HINTERNET session = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        *why = "WinHttpOpen " + std::to_string(GetLastError());
        return false;
    }
    WinHttpSetTimeouts(session, kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
    bool ok = false;
    HINTERNET connect = WinHttpConnect(session, kHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", kPath, nullptr, WINHTTP_NO_REFERER,
                                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                : nullptr;
    if (!request) {
        *why = "no connection (" + std::to_string(GetLastError()) + ")";
    } else if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
               !WinHttpReceiveResponse(request, nullptr)) {
        *why = "no answer (" + std::to_string(GetLastError()) + ")";
    } else {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) {
            *why = "HTTP " + std::to_string(status);
        } else {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(request, &avail) && avail > 0 && body->size() < kMaxBody) {
                std::string chunk(avail, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, &chunk[0], avail, &read) || read == 0) break;
                body->append(chunk.data(), read);
            }
            ok = !body->empty();
            if (!ok) *why = "an empty answer";
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

// The value after "key": in s[from, to), or npos. Only the page's own flat fields are asked for, by their first
// place in the range.
size_t value_at(const std::string& s, const char* key, size_t from, size_t to) {
    const std::string k = std::string("\"") + key + "\":";
    const size_t at = s.find(k, from);
    return at == std::string::npos || at >= to ? std::string::npos : at + k.size();
}
int int_of(const std::string& s, const char* key, size_t from, size_t to, int otherwise = 0) {
    const size_t at = value_at(s, key, from, to);
    if (at == std::string::npos || at >= s.size() || !(s[at] == '-' || (s[at] >= '0' && s[at] <= '9'))) return otherwise;
    return std::atoi(s.c_str() + at);
}
bool bool_of(const std::string& s, const char* key, size_t from, size_t to) {
    const size_t at = value_at(s, key, from, to);
    return at != std::string::npos && s.compare(at, 4, "true") == 0;
}
std::string text_of(const std::string& s, const char* key, size_t from, size_t to) {
    size_t at = value_at(s, key, from, to);
    if (at == std::string::npos || at >= s.size() || s[at] != '"') return "";
    std::string out;
    for (++at; at < to && s[at] != '"'; ++at) {
        if (s[at] == '\\' && at + 1 < to) ++at;  // an escaped character as it is (area names are plain)
        if (static_cast<unsigned char>(s[at]) >= 0x20 && out.size() < 48) out.push_back(s[at]);
    }
    return out;
}

void add_world(Group& g, std::map<std::string, int>& areas, int players, const std::string& area) {
    ++g.worlds;
    g.players += players;
    if (!area.empty()) areas[area] += players;
}
std::string by_players(const std::map<std::string, int>& areas) {
    std::vector<std::pair<std::string, int>> list(areas.begin(), areas.end());
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::string out;
    for (size_t i = 0; i < list.size() && i < 6; ++i) {
        out += (out.empty() ? "" : ", ") + list[i].first + " " + std::to_string(list[i].second);
    }
    if (list.size() > 6) out += ", and more";
    return out;
}

bool parse(const std::string& s, Numbers* n) {
    const size_t list = s.find("\"world_list\":[");
    const size_t head_end = list == std::string::npos ? s.size() : list;
    if (value_at(s, "worlds", 0, head_end) == std::string::npos) return false;
    n->worlds = int_of(s, "worlds", 0, head_end);
    n->in_worlds = int_of(s, "players_in_worlds", 0, head_end);
    n->invaders = int_of(s, "invaders", 0, head_end);
    n->bosses = int_of(s, "boss_fights", 0, head_end);
    n->ptde = int_of(s, "in_game_ptde", 0, head_end);
    n->dsr = int_of(s, "in_game_dsr", 0, head_end);
    n->online = (std::max)(n->ptde + n->dsr, n->in_worlds);
    if (list == std::string::npos) return true;
    // Each world: an object of the list (strings and nested objects skipped over).
    std::map<std::string, int> open, free, pass;
    int depth = 0;
    bool in_text = false;
    size_t start = 0;
    for (size_t i = list + 14; i < s.size(); ++i) {
        const char c = s[i];
        if (in_text) {
            if (c == '\\') ++i;
            else if (c == '"') in_text = false;
            continue;
        }
        if (c == '"') {
            in_text = true;
        } else if (c == '{') {
            if (depth++ == 0) start = i;
        } else if (c == '}') {
            if (--depth == 0) {
                const int players = int_of(s, "players", start, i);
                const std::string area = text_of(s, "area", start, i);
                if (bool_of(s, "free_play", start, i)) {
                    add_world(n->free, free, players, area);
                } else if (bool_of(s, "password", start, i)) {
                    add_world(n->pass, pass, players, area);
                } else {
                    add_world(n->open, open, players, area);
                }
            }
        } else if (c == ']' && depth == 0) {
            break;
        }
    }
    n->open.areas = by_players(open);
    n->free.areas = by_players(free);
    n->pass.areas = by_players(pass);
    return true;
}

DWORD WINAPI worker(void*) {
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        std::string body, why;
        Numbers n;
        const bool ok = fetch(&body, &why) && (parse(body, &n) || (why = "an answer that is not the page's", false));
        bool first = false;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            if (ok) {
                first = !g_numbers.have;
                n.have = true;
                GetLocalTime(&n.at);
                g_numbers = n;
            } else {
                first = !g_numbers.failed;
                g_numbers.failed = true;
                g_numbers.why = why;
            }
        }
        if (ok && first) {
            LOG_INFO("[coop] Activity (zors.dev/ptc): %d playing, %d world(s): %d open (no password, saved), %d free "
                     "play, %d with a password", n.online, n.worlds, n.open.worlds, n.free.worlds, n.pass.worlds);
        } else if (!ok && first) {
            LOG_INFO("[coop] Activity (zors.dev/ptc): not read: %s", why.c_str());
        }
        settingspage_refresh();
    }
}

void ask() {
    g_asked_at = GetTickCount64();
    if (g_wake) SetEvent(g_wake);
}

Numbers numbers() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_numbers;
}

const wchar_t* s(int n) { return n == 1 ? L"" : L"s"; }

void put(wchar_t* out, int size, const std::wstring& text) { wcsncpy_s(out, size, text.c_str(), _TRUNCATE); }
std::wstring wide(const std::string& a) { return std::wstring(a.begin(), a.end()); }

void waiting(wchar_t* out, int size, const Numbers& n) {
    put(out, size, !g_on ? tr(L"off (ShowActivity)") : n.failed ? tr(L"no answer from zors.dev") : tr(L"asking..."));
}

void group_value(wchar_t* out, int size, const Group& g) {
    const Numbers n = numbers();
    if (!n.have) return waiting(out, size, n);
    if (g.worlds == 0) return put(out, size, tr(L"none right now"));
    wchar_t line[96];
    _snwprintf_s(line, _TRUNCATE, tr(L"%d world%s, %d player%s"), g.worlds, s(g.worlds), g.players, s(g.players));
    put(out, size, line);
}

}  // namespace

void start(bool on) {
    g_on = on;
    // Whose the Steam overlay in this process is, by the game id Steam started the game under (steam given_game_id,
    // read before we said Spacewar):
    //  - none, or Spacewar's: the game started alone, the overlay is Spacewar's and our own request opens the page.
    //  - the game's own (Steam started it from the library): the overlay is that game's. Our request, Spacewar's, made
    //    Steam open the page in its own window and took the player out of the game (the user's games, 2026-12-09);
    //    the achievements helper is that game to Steam, so the request goes through it (achievements::open_web).
    //  - a non-Steam shortcut's (the low half 0x02000000, the high half its checksum): that overlay has no browser
    //    (seen 2026-12-09), so the page is not offered and the row gives the address.
    const unsigned long long game = steam::given_game_id();
    const bool shortcut = (game >> 32) != 0 && (game & 0xFF000000ull) == 0x02000000ull;
    g_overlay = !shortcut;
    g_by_helper = game == achievements::kDarkSouls;
    LOG_INFO("[coop] Activity: %s; the page %s (the game id Steam gave: %llu)",
             on ? "the Co-op settings show who is playing (zors.dev/ptc; one small request when the game starts and "
                  "one a minute while the settings are open)"
                : "off (ShowActivity = false): nothing is asked of zors.dev",
             shortcut ? "is not offered in the Steam overlay (the game was started from a non-Steam shortcut, whose "
                        "overlay has no browser)"
             : g_by_helper ? "opens in the game's Steam overlay, asked for by the achievements helper (Steam started "
                             "the game as itself)"
                           : "opens in the Steam overlay",
             game);
    if (!on) return;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = g_wake ? CreateThread(nullptr, 0, &worker, nullptr, 0, nullptr) : nullptr;
    if (!t) {
        g_on = false;
        return;
    }
    CloseHandle(t);
    ask();
}

void tick() {
    if (!g_on || !settingspage_is_open()) return;
    if (GetTickCount64() - g_asked_at >= kEveryMs) ask();
}

void row_now(wchar_t* out, int size) {
    const Numbers n = numbers();
    if (!n.have) return waiting(out, size, n);
    wchar_t line[96];
    _snwprintf_s(line, _TRUNCATE, tr(L"%d playing, %d world%s"), n.online, n.worlds, s(n.worlds));
    put(out, size, line);
}

void help_now(wchar_t* out, int size) {
    const Numbers n = numbers();
    if (!n.have) return;
    wchar_t line[400];
    _snwprintf_s(line, _TRUNCATE,
                 tr(L"Players with Prepare to Co-op running now: %d in Prepare to Die Edition, %d in Remastered. %d of "
                 L"them share %d world%s: %d open, %d free play, %d with a password. Invaders: %d. Boss fights: %d. "
                 L"Read at %02d:%02d."),
                 n.ptde, n.dsr, n.in_worlds, n.worlds, s(n.worlds), n.open.worlds, n.free.worlds, n.pass.worlds,
                 n.invaders, n.bosses, n.at.wHour, n.at.wMinute);
    put(out, size, line);
}

void row_open(wchar_t* out, int size) { group_value(out, size, numbers().open); }
void row_free(wchar_t* out, int size) { group_value(out, size, numbers().free); }

void help_open(wchar_t* out, int size) {
    const Numbers n = numbers();
    std::wstring text = tr(L"Worlds with no password under the usual rules: anyone may join, and your progress is saved. "
                        L"Set \"Who can join\" to Open world: the Hearth Bell opens one, the Pilgrim's Lantern joins one.");
    if (n.have && !n.open.areas.empty()) text += tr(L" Players now: ") + wide(n.open.areas) + L".";
    put(out, size, text);
}

void help_free(wchar_t* out, int size) {
    const Numbers n = numbers();
    std::wstring text = tr(L"The one world with no password and fixed rules, with room for 64: anyone may join, and "
                        L"nothing you do there is saved. Set \"Who can join\" to Free play, and the Pilgrim's Lantern takes you there.");
    if (n.have && !n.free.areas.empty()) text += tr(L" Players now: ") + wide(n.free.areas) + L".";
    put(out, size, text);
}

void row_page(wchar_t* out, int size) {
    // Without the helper (SteamAchievements off, or the real game not owned) the real game's overlay cannot be asked:
    // the page then opens in Steam's own window, out of the game (the user's choice, 2026-12-09: better seen there
    // than not at all).
    const bool window = g_by_helper && !achievements::can_open_web();
    put(out, size, !g_overlay ? tr(L"zors.dev/ptc in a browser")
                   : window   ? tr(L"A / Enter: open in Steam (leaves the game's window)")
                              : tr(L"A / Enter: open in the Steam overlay"));
}

bool open_url(const char* url) {
    if (!g_overlay) return false;
    // The real game's overlay is asked through the helper. Without it our own request opens Steam's window over the
    // game (row_page says so).
    const bool helper = g_by_helper && achievements::open_web(url);
    // Modal only in our own overlay: Steam's own window (g_by_helper without the helper) did not open a closed modal
    // page again (2026-12-12), so there the page opens as before, a new tab each time.
    const bool asked = helper || steam::open_web(url, !g_by_helper);
    LOG_INFO("[coop] Activity: the page %s",
             helper ? "asked of the game's Steam overlay through the achievements helper"
             : !asked ? "not opened (no Steam friends interface)"
             : g_by_helper ? "asked of Steam itself (no achievements helper): it opens in Steam's own window"
                           : "asked of the Steam overlay");
    return asked;
}

void open_page() { open_url(kPage); }

}  // namespace coop::activity
