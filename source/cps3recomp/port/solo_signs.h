// SPDX-License-Identifier: GPL-3.0-only
// solo: the stick's arrows, the way it is pushed: in the menus, the move list and training's display. In a line of the
// readout's text an arrow is one character: kSignWay + 1-9 (as on a number pad: 6 right, 2 down). Buttons keep their letters
// (the user, 2026-12-26: fists and feet were harder to read)
#pragma once

#include <cstdint>

namespace port {

constexpr char kSignWay = 16;
constexpr bool IsWaySign(char c) {
    return c > kSignWay && c <= kSignWay + 9;
}

// put(x, y, shadow) for each pixel of the arrow, 9 x 9, its shadow first
template <class Put> void ArrowPixels(int dx, int dy, Put put) {
    static constexpr const char *kStraight[9] = {"....#....", "...###...", "..#####..", ".#######.", "#########", "...###...", "...###...", "...###...", "...###..."};
    static constexpr const char *kDiagonal[9] = {".........", "..#######", "...######", "....#####", "...######", "..#######", ".#####.##", "#####...#", ".###....."};
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < 9; y++) {
            for (int x = 0; x < 9; x++) {
                const bool on = dx && dy ? kDiagonal[dy > 0 ? 8 - y : y][dx > 0 ? x : 8 - x] == '#'
                    : dy                 ? kStraight[dy > 0 ? 8 - y : y][x] == '#'
                                         : kStraight[dx > 0 ? 8 - x : x][y] == '#';
                if (on) {
                    put(x + !pass, y + !pass, !pass);
                }
            }
        }
    }
}

} // namespace port
