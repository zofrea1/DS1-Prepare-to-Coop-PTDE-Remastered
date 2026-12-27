// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The offline test of src/shared/lostfight.h: a boss fight that ends with our death starts over.
#include "../src/shared/lostfight.h"

#include <cstdio>
#include <vector>

namespace {
using namespace coop::lostfight;
int g_failed = 0;
void check(bool ok, const char* what) {
    if (!ok) ++g_failed;
    std::printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
}
struct Set {
    uint32_t key = 0, n = 0;
    std::vector<uint8_t> dead;
};
using List = std::vector<Set>;
}  // namespace

int main() {
    check(same(1010800, 1010801), "both Bell Gargoyles");
    check(same(1510800, 1510801) && same(1510800, 1510811), "Ornstein and Smough, and the one who is left");
    check(same(1010750, 1010751) && !same(1010750, 1010700) && !same(1010750, 1010800), "the Capra Demon, not the map's other bosses");
    check(!same(1410600, 1410700) && !same(1410700, 1410802), "each of Lost Izalith's bosses for themselves");
    check(!same(0, 0) && !same(0, 12) && !same(1010800, 0) && !same(-1, -1), "nobody: no boss, a character without a number");

    const List lost = {{7, 12, {0x06, 0x08}}, {9, 8, {0x01}}};
    List list = {{5, 8, {0xFF}}, {7, 12, {0x0F, 0x08}}, {8, 8, {0x01}}};
    check(take_out(&list, lost) == 3, "three of the fight's dead are taken out");
    check(list[0].dead[0] == 0xFF && list[2].dead[0] == 0x01, "the other sets stay");
    check(list[1].dead[0] == 0x09 && list[1].dead[1] == 0x00, "and the others of the same set");
    check(take_out(&list, lost) == 0, "once is enough");
    List other = {{7, 13, {0x06, 0x08}}};
    check(take_out(&other, lost) == 0 && other[0].dead[0] == 0x06, "a set of another size is not touched");
    check(take_out(&list, List{}) == 0, "no fight lost: nothing");
    std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
