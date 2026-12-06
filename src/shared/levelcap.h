// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The level limit for invasions (the user, 2026-12-06), the same in both editions and across them. A world takes an
// invader whose soul level is at most 10% plus the host's InvaderLevelGap (20 levels at the least) above the
// strongest co-op player in it: the host and the co-op guests, never an invader or a blade of the Darkmoon. Below that
// nothing is limited: a low-level invader can get into any world, and the search's level matching (kLevelPull) only
// prefers worlds near their level. A blade of the Darkmoon has a wider window, 10% plus 60 levels (or the host's own
// gap if wider), both when it comes to a world's aid against invaders and when it invades a host with sin: a strong
// friend, but not one who ends every fight alone. The host can loosen the limit (a larger gap, or off), never tighten
// it.

#include <cctype>
#include <cstdlib>
#include <string>

namespace levelcap {

constexpr int kGapLeast = 20;  // InvaderLevelGap's least, and its default
constexpr int kGapBlade = 60;  // a blade of the Darkmoon's
constexpr int kGapMost = 999;
constexpr int kGapOff = -1;    // InvaderLevelGap = off: no limit

// InvaderLevelGap's INI value: a number of soul levels (below kGapLeast counts as kGapLeast), or off (false, none,
// no): no limit.
inline int parse_gap(const std::string& value) {
    std::string v;
    for (char c : value) {
        if (!std::isspace(static_cast<unsigned char>(c))) v += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (v == "off" || v == "false" || v == "none" || v == "no") return kGapOff;
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 10);
    if (end == v.c_str()) return kGapLeast;
    return n < kGapLeast ? kGapLeast : n > kGapMost ? kGapMost : static_cast<int>(n);
}

// A gap as it may be used: kGapOff, or kGapLeast to kGapMost.
inline int clamp_gap(int gap) {
    if (gap < 0) return kGapOff;
    return gap < kGapLeast ? kGapLeast : gap > kGapMost ? kGapMost : gap;
}

// The window a joiner has: the world's gap, widened to kGapBlade for a blade of the Darkmoon (off stays off).
inline int window(int gap, bool blade) {
    gap = clamp_gap(gap);
    if (gap == kGapOff) return kGapOff;
    return blade && gap < kGapBlade ? kGapBlade : gap;
}

// The highest soul level a world whose strongest co-op player is at `top` takes with this window; 0: no limit (the
// window is off, or the world's levels are not known).
inline int cap(int top, int window_gap) {
    if (window_gap < 0 || top <= 0) return 0;
    return top * 11 / 10 + window_gap;
}

// The lobby's "ptdesc_lvgap" for a gap, and back. A world that publishes none (an older host) has the least.
inline std::string gap_text(int gap) { return gap < 0 ? std::string("off") : std::to_string(clamp_gap(gap)); }
inline int gap_from_lobby(const std::string& s) { return s.empty() ? kGapLeast : parse_gap(s); }

}  // namespace levelcap
