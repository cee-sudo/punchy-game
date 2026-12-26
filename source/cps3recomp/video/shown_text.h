// SPDX-License-Identifier: GPL-3.0-only
// solo: the text layer as it is shown. The game's own text RAM (the panel: life bars, timer, meters) can be drawn from a
// changed copy: the game sets a function that makes the copy (games/sfiii3/src/wide_hud.cpp). The game's own RAM is never
// written, so play is the board's; every drawer (the CPU's two and the graphics card's) is given the same copy.
#pragma once

#include <cstdint>

namespace cps3recomp::native {

// 0x8000 bytes: 0 the map (64 x 32 characters), 0x2000 the rows' scrolls, 0x4000 the 512 characters of 8 x 8
using ShownTextFn = const uint8_t *(*)(const uint8_t *ss);
inline ShownTextFn g_shownText = nullptr;

inline const uint8_t *ShownText(const uint8_t *ss) {
    return g_shownText ? g_shownText(ss) : ss;
}

// The copy can also move picture lines, by pixels (characters only move by 8). At kMoves, in a part of the RAM no drawer
// reads: "MOVE", then two bytes for each of the picture's first 256 lines: the layer's line it shows, and how many pixels
// its outer thirds (kOuter wide) are moved in from the picture's two ends. The same rule is in port/shaders/native_resolve.comp.
constexpr int kMoves = 0x3000, kOuter = 192;

inline bool TextMoved(const uint8_t *ss) {
    return ss[kMoves] == 'M' && ss[kMoves + 1] == 'O' && ss[kMoves + 2] == 'V' && ss[kMoves + 3] == 'E';
}

// One picture line of a layer with moved lines: put(x, palette and colour: 9 bits) for each pixel there is
template <class Put> void MovedTextLine(const uint8_t *ss, int line, int scrollY, int margin, int width, Put put) {
    const int from = ss[kMoves + 4 + (line & 255) * 2] + scrollY, in = ss[kMoves + 5 + (line & 255) * 2];
    const int row = (from / 8 * 128) & 0x1FFF, sub = from & 7;
    const int rowScroll = ss[((from - 1) & 0x1FF) * 2 + 0x2000];
    for (int x = 0; x < width; x++) {
        const int shown = x < kOuter ? x - in : x >= width - kOuter ? x + in : x;
        if (shown < 0 || shown >= width) {
            continue;
        }
        const int across = (shown - margin + rowScroll) & 511;
        const int at = row + across / 8 * 2;
        const int data = ss[at] | (ss[at + 1] << 8);
        const int q = (data >> 15) & 1 ? 7 - (across & 7) : across & 7;
        const int chr = 0x4000 + (data & 0x1FF) * 32 + ((data >> 14) & 1 ? 7 - sub : sub) * 4;
        const int c = (ss[chr + (q >> 1)] >> ((q & 1) * 4)) & 0xF;
        if (c) {
            put(x, ((data >> 9) & 0x1F) * 16 + c);
        }
    }
}

} // namespace cps3recomp::native
