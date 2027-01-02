// SPDX-License-Identifier: GPL-3.0-or-later
// The order in which the Pilgrim's Lantern tries the worlds it has found (lanternorder.h). tests\build_lantern_order_test.bat
#include "../src/shared/lanternorder.h"

#include <cstdio>

using namespace coop::lanternorder;
namespace {
int g_failed = 0;
std::string order(const std::vector<World>& found, int level, const Left& left, double now) {
    std::string s;
    for (const World& w : in_order(found, level, left, now)) s += std::to_string(w.lobby);
    return s;
}
void is(const char* what, const std::string& got, const std::string& want) {
    if (got != want) ++g_failed;
    std::printf("%-66s %s", what, got == want ? "ok\n" : "FAILED: ");
    if (got != want) std::printf("%s, not %s\n", got.c_str(), want.c_str());
}
}  // namespace

int main() {
    Left none;
    is("the fullest with room first, a full one last", order({{1, 1, 1, 6, {50}}, {2, 2, 4, 6, {50}}, {3, 3, 6, 6, {50}}, {4, 4, 3, 4, {50}}}, 50, none, 0), "2413");
    is("equally full: as Steam has them", order({{4, 4, 2, 6, {50}}, {2, 2, 2, 6, {50}}, {3, 3, 2, 6, {50}}}, 50, none, 0), "423");
    is("near our level before far from it, the nearest of those first",
       order({{1, 1, 5, 6, {300, 200}}, {2, 2, 2, 6, {52, 60}}, {3, 3, 3, 6, {150}}, {4, 4, 1, 6, {70}}}, 50, none, 0), "2431");
    is("a world that says nothing of itself is tried like an empty one", order({{1, 1, 0, 0, {}}, {2, 2, 2, 6, {9}}, {3, 3, 1, 6, {10}}}, 10, none, 0), "231");
    is("another version's world at the very end", order({{1, 1, 5, 6, {50}, true}, {2, 2, 6, 6, {50}}, {3, 3, 1, 6, {50}}}, 50, none, 0), "321");
    Left left;
    const std::vector<World> four{{1, 1, 5, 6, {50}}, {2, 2, 4, 6, {50}}, {3, 3, 3, 6, {400}}, {4, 4, 6, 6, {50}}};
    is("before leaving any", order(four, 50, left, 100), "1234");
    left.note(1, 100);
    is("the one we left comes after every other with room", order(four, 50, left, 105), "2314");
    left.note(2, 200);
    is("two left: the longest ago first", order(four, 50, left, 205), "3124");
    left.note(3, 300);
    is("all left: round and round", order(four, 50, left, 305), "1234");
    left.note(1, 400);
    is("... and on", order(four, 50, left, 405), "2314");
    is("the only one there is", order({{1, 1, 2, 6, {50}}}, 50, left, 405), "1");
    is("after ten minutes it is one like the others", order(four, 50, left, 400 + kLeftFor + 1), "1234");
    is("goes round: not with a world we have not been to, nor with one alone, nor with a full one beside it",
       std::to_string(goes_round(four, 50, left, 205 + kLeftFor)) + std::to_string(goes_round(four, 50, left, 405)) +
           std::to_string(goes_round({{1, 1, 2, 6, {50}}}, 50, left, 405)) + std::to_string(goes_round({{1, 1, 2, 6, {50}}, {2, 2, 6, 6, {50}}}, 50, left, 405)) +
           std::to_string(goes_round(four, 50, none, 405)),
       "01000");
    left.note(0, 500);
    is("a full one that we left is a full one", order({{2, 2, 6, 6, {50}}, {3, 3, 3, 6, {50}}}, 50, left, 405), "32");
    is("the level's range", std::to_string(level_gap(50, {75})) + " " + std::to_string(level_gap(50, {80})) + " " + std::to_string(level_gap(713, {184})) + " " +
                                std::to_string(level_gap(0, {9})) + " " + std::to_string(level_gap(9, {})), "0 2 438 0 0");
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
