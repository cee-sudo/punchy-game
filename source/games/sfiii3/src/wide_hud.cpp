// SPDX-License-Identifier: GPL-3.0-only
// solo: the panel as this version shows it (the wide_hud feature). The game's text layer is 64 x 32 characters of 8 x 8, and
// the widescreen picture is exactly 64 characters wide, so the panel is spread by moving whole characters in a copy
// (shown_text.h): player 1's side to the left end, player 2's to the right, the pop-ups (hit combos, First attack...) with
// their side, and a smaller timer of our own in the middle. The game's text RAM is only read, so play is the board's.
//
// Everything here is pixel art on the game's own grid and in its own palettes.
#include "game.h"
#include "raster.h"
#include "sfiii3.h"
#include "shown_text.h"
#include "system.h"

#include "session.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace cps3recomp {
namespace {
constexpr int kColumns = 64, kRows = 32, kShownRows = 28, kChars = 512, kMove = 8; // (8 characters = widescreen's 64 columns)
constexpr int kMap = 0x0000, kCharData = 0x4000;
constexpr int kPanelRows = 6; // the top panel's rows; the super art meters' are from kMeterRow. Between them the pop-ups
constexpr int kMeterRow = 24;
// The meters end 5 pixels from the picture's bottom and sides; the top panel 16 from its top and 2 from its sides (measured
// 2026-12-25 from pictures: lines 16-45, columns 2-509). Moved by this it has 5 all round too
constexpr int kUp = 11, kIn = 3, kPanelEnd = kPanelRows * 8;
constexpr int kEmptyRow = 30; // (a row below the picture)
// Measured 2026-12-25 from the text RAM of three bot matches: the life bars end in the first 4 pixels of column 21 (and,
// mirrored, the last 4 of column 26), in rows 2 and 3; the rest of columns 21-26 is the timer, its digits' characters
// 0xE0-0xF7 in columns 22-25
constexpr int kCapLeft = 21, kCapRight = 26, kDigitChar = 0xE2;

// The timer's digits, 8 x 12
constexpr const char *kDigits[10][12] = {
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
    {"...XXX..", "..XXXX..", ".XXXXX..", ".XXXXX..", "...XXX..", "...XXX..", "...XXX..", "...XXX..", "...XXX..", "...XXX..", "...XXX..", "...XXX.."},
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX..XXX", ".....XXX", "....XXXX", "...XXXX.", "..XXXX..", ".XXXX...", "XXXX....", "XXXXXXXX", "XXXXXXXX"},
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", ".....XXX", ".....XXX", "..XXXXX.", "..XXXXX.", ".....XXX", ".....XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
    {"....XXX.", "...XXXX.", "...XXXX.", "..XXXXX.", "..X.XXX.", ".XX.XXX.", ".X..XXX.", "XX..XXX.", "XXXXXXXX", "XXXXXXXX", "....XXX.", "....XXX."},
    {"XXXXXXXX", "XXXXXXXX", "XXX.....", "XXX.....", "XXXXXXX.", "XXXXXXXX", "XXX..XXX", ".....XXX", ".....XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX.....", "XXX.....", "XXXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
    {"XXXXXXXX", "XXXXXXXX", ".....XXX", ".....XXX", "....XXX.", "....XXX.", "....XXX.", "...XXX..", "...XXX..", "...XXX..", "..XXX...", "..XXX..."},
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", ".XXXXXX.", ".XXXXXX.", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
    {".XXXXXX.", "XXXXXXXX", "XXX..XXX", "XXX..XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXXX", ".....XXX", ".....XXX", "XXX..XXX", "XXXXXXXX", ".XXXXXX."},
};
// The timer's colours, in the palette of the game's own timer (4)
constexpr uint8_t kOutline = 2, kYellow = 4, kShadow = 5, kSteelDark = 10, kSteel = 11, kSteelLight = 12, kSteelTop = 13, kEdge = 14;

using Char = std::array<uint8_t, 64>; // (a pixel a byte)

struct Layer {
    std::array<uint8_t, 0x8000> bytes;
    uint16_t At(int row, int column) const {
        const uint8_t *p = &bytes[static_cast<size_t>(kMap + (row * kColumns + column) * 2)];
        return static_cast<uint16_t>(p[0] | (p[1] << 8));
    }
    void Set(int row, int column, uint16_t value) {
        uint8_t *p = &bytes[static_cast<size_t>(kMap + (row * kColumns + column) * 2)];
        p[0] = static_cast<uint8_t>(value);
        p[1] = static_cast<uint8_t>(value >> 8);
    }
    Char Read(uint16_t cell) const {
        Char c;
        const uint8_t *p = &bytes[static_cast<size_t>(kCharData + (cell & 0x1FF) * 32)];
        for (size_t i = 0; i < 64; i++) {
            c[i] = (p[i / 2] >> ((i & 1) * 4)) & 0xF;
        }
        return c;
    }
    void Write(int number, const Char &c) {
        uint8_t *p = &bytes[static_cast<size_t>(kCharData + number * 32)];
        for (size_t i = 0; i < 32; i++) {
            p[i] = static_cast<uint8_t>(c[i * 2] | (c[i * 2 + 1] << 4));
        }
    }
};

bool g_spread = false; // (as WideHudBeforeFrame found it: a match in widescreen)

Layer g_from, g_to;

// "PRESS 2P START" and "PRESS 1P START", wherever they are: this version is for one player
void DropJoinText(Layer &layer, uint16_t blank) {
    static constexpr char kText[] = "PRESS 2P START";
    constexpr int kLength = sizeof(kText) - 1;
    for (int row = 0; row < 2 * kRows; row++) { // (both pages of the map: the select and versus screens show the second)
        for (int column = 0; column + kLength <= kColumns; column++) {
            bool same = true;
            for (int i = 0; i < kLength && same; i++) {
                const int number = layer.At(row, column + i) & 0x1FF; // (the font's letters are numbered as ASCII, its digits from 0)
                same = i == 6 ? number == 1 || number == 2 : number == kText[i];
            }
            for (int i = 0; same && i < kLength; i++) {
                layer.Set(row, column + i, blank);
            }
        }
    }
}

// The timer: a small steel plate as the bars' and two digits, 32 x 32 (columns 22-25, rows 1-4), the plate 30 x 20, its top level with
// the bars'
void DrawTimer(int value, std::array<uint8_t, 32 * 32> &art) {
    art.fill(0);
    constexpr int kLeft = 1, kTop = 8, kWide = 30, kHigh = 20;
    for (int y = 0; y < kHigh; y++) {
        for (int x = 0; x < kWide; x++) {
            const int across = std::min(x, kWide - 1 - x), down = std::min(y, kHigh - 1 - y);
            if (across + down < 2) {
                continue; // (the corners cut)
            }
            const bool edge = across == 0 || down == 0 || across + down == 2;
            const uint8_t steel = y < 3 ? kSteelTop : y < 8 ? kSteelLight : y < 14 ? kSteel : kSteelDark;
            art[static_cast<size_t>((kTop + y) * 32 + kLeft + x)] = edge ? kEdge : steel;
        }
    }
    constexpr int kDigitTop = 12, kDigitLeft[2] = {7, 17};
    const int digit[2] = {value / 10 % 10, value % 10};
    const auto each = [&](auto put) {
        for (int d = 0; d < 2; d++) {
            for (int y = 0; y < 12; y++) {
                for (int x = 0; x < 8; x++) {
                    if (kDigits[digit[d]][y][x] == 'X') {
                        put(kDigitLeft[d] + x, kDigitTop + y);
                    }
                }
            }
        }
    };
    const auto at = [&](int x, int y) -> uint8_t & { return art[static_cast<size_t>(y * 32 + x)]; };
    // (a shadow down and to the right, then the outline, then the digits)
    each([&](int x, int y) { at(x + 2, y + 1) = at(x + 2, y + 2) = at(x + 1, y + 2) = kShadow; });
    each([&](int x, int y) {
        for (int v = -1; v <= 1; v++) {
            for (int u = -1; u <= 1; u++) {
                at(x + u, y + v) = kOutline;
            }
        }
    });
    each([&](int x, int y) { at(x, y) = kYellow; });
}

const uint8_t *Placed(const uint8_t *ss) {
    if (!FeatureOn("wide_hud")) {
        return ss;
    }
    std::memcpy(g_from.bytes.data(), ss, g_from.bytes.size());
    constexpr uint16_t kBlank = 0x0020;
    if (static const bool filming = getenv("SOLO_NO_PANEL") != nullptr; filming || (g_solo.talking && Ram8(sfiii3::kMatchState) == 1) || g_solo.talkAfter || (FeatureSetting("solo_bars") == 2 && Ram8(sfiii3::kMatchState) != 0)) { // (filming, or Advanced's LIFE BARS: the fight alone, no bars and no words)
        for (int row = 0; row < 2 * kRows; row++) {
            for (int column = 0; column < kColumns; column++) {
                g_from.Set(row, column, kBlank);
            }
        }
        return g_from.bytes.data();
    }
    DropJoinText(g_from, kBlank);
    // After a match the arcade's small CONTINUE? and GAME OVER in the first row, which the banners say already
    for (int page = 0; Ram8(sfiii3::kMatchState) == 9 && page < 2; page++) {
        for (int column = 0; column < kColumns; column++) {
            g_from.Set(page * kRows, column, kBlank);
        }
    }
    // (the panel is on the screen when the timer's characters are where the game puts them)
    const bool panel = (g_from.At(1, 22) & 0x1FF) == kDigitChar;
    // The arcade's scores, over the life bars: the first two rows hold nothing else but the timer
    for (int row = 0; panel && row < 2; row++) {
        for (int column = 0; column < 48; column++) {
            if (column < kCapLeft || column > kCapRight) {
                g_from.Set(row, column, kBlank);
            }
        }
    }
    // Practice has no clock, so no timer either (the user, 2026-12-31): what is between the bars' ends goes, and the ends lose the piece of it beside them
    const bool timer = !session::InSession();
    if (panel && !timer && !g_spread) {
        std::array<bool, kChars> used{};
        for (int row = 0; row < kRows; row++) {
            for (int column = 0; column < kColumns; column++) {
                used[g_from.At(row, column) & 0x1FF] = true;
            }
        }
        int free = kChars - 1;
        for (int row = 0; row < kPanelRows; row++) {
            for (int column = kCapLeft; column <= kCapRight; column++) {
                const uint16_t cell = g_from.At(row, column);
                Char cap = g_from.Read(cell);
                if ((row == 2 || row == 3) && (column == kCapLeft || column == kCapRight)) {
                    for (size_t i = 0; i < cap.size(); i++) { // (the right one is the same character mirrored)
                        cap[i] = i % 8 < 4 ? cap[i] : 0;
                    }
                    cap[row == 2 ? 3 : 7 * 8 + 3] = 0;
                    while (free > 0 && used[static_cast<size_t>(free)]) {
                        free--;
                    }
                    if (free > 0) {
                        g_from.Write(free, cap);
                        g_from.Set(row, column, static_cast<uint16_t>((cell & 0xFE00) | free--));
                    }
                } else {
                    g_from.Set(row, column, kBlank);
                }
            }
        }
    }
    g_to = g_from;
    if (!g_spread || !panel || FeatureSetting("solo_bars") == 1) { // (1: where the arcade has them)
        return g_to.bytes.data();
    }
    // The round's wipe draws its lines into every character, the space too: what the space shows is the wipe (nothing, when
    // there is none), and our characters get its lines
    const Char lines = g_from.Read(kBlank);
    const auto empty = [&](int row) { return (g_from.At(row, 50) & 0x1FF) == kBlank ? g_from.At(row, 50) : kBlank; };
    const auto wiped = [&](Char c) {
        for (size_t i = 0; i < c.size(); i++) {
            c[i] = lines[i] ? lines[i] : c[i];
        }
        return c;
    };
    // The panel's rows: each side out by kMove, nothing between
    for (int row = 0; row < kShownRows; row++) {
        const bool top = row < kPanelRows;
        if (!top && row < kMeterRow) {
            continue;
        }
        const int leftEnd = top ? kCapLeft : 24, rightStart = top ? kCapRight + 1 : 24;
        for (int column = 0; column < kColumns; column++) {
            const int left = (column + kMove) & 63, right = column - kMove;
            g_to.Set(row, column, left < leftEnd ? g_from.At(row, left) : right >= rightStart && right < 48 ? g_from.At(row, right) : empty(row));
        }
    }
    // The pop-ups: every group of characters between the panels goes with its side, unless it is across the middle (K.O.)
    {
        std::array<bool, 48> used{};
        for (int row = kPanelRows; row < kMeterRow; row++) {
            for (int column = 0; column < 48; column++) {
                used[static_cast<size_t>(column)] = used[static_cast<size_t>(column)] || g_from.Read(g_from.At(row, column)) != lines;
            }
        }
        for (int first = 0; first < 48;) {
            if (!used[static_cast<size_t>(first)]) {
                first++;
                continue;
            }
            int last = first;
            for (int next = first + 1; next < 48 && next - last <= 3; next++) { // (3 empty columns end a group)
                last = used[static_cast<size_t>(next)] ? next : last;
            }
            if (last < 20 || first > 27) {
                const int move = last < 24 ? -kMove : kMove;
                for (int row = kPanelRows; row < kMeterRow; row++) {
                    for (int column = first; column <= last; column++) {
                        g_to.Set(row, column, empty(row));
                    }
                }
                // (and up a row, as the panel is higher)
                bool room = true;
                for (int column = first; column <= last; column++) {
                    room = room && g_from.Read(g_from.At(kPanelRows, column)) == lines;
                }
                for (int row = kPanelRows + (room ? 1 : 0); row < kMeterRow; row++) {
                    for (int column = first; column <= last; column++) {
                        g_to.Set(row - (room ? 1 : 0), (column + move) & 63, g_from.At(row, column));
                    }
                }
            }
            first = last + 1;
        }
    }
    // Our own characters, in numbers nothing shown uses
    std::array<bool, kChars> taken{};
    for (int row = 0; row < kRows; row++) {
        for (int column = 0; column < kColumns; column++) {
            taken[g_to.At(row, column) & 0x1FF] = true;
        }
    }
    int number = kChars;
    const auto add = [&](const Char &c) {
        do {
            number--;
        } while (number > 0 && taken[static_cast<size_t>(number)]);
        if (number > 0) {
            g_to.Write(number, c);
        }
        return number;
    };
    // (the bars' inner ends, without the piece of the game's timer beside them)
    for (int row = 2; row <= 3; row++) {
        const uint16_t cell = g_from.At(row, kCapLeft);
        Char cap = g_from.Read(cell);
        for (size_t i = 0; i < cap.size(); i++) {
            cap[i] = i % 8 < 4 ? cap[i] : 0;
        }
        cap[row == 2 ? 3 : 7 * 8 + 3] = 0; // (the corner's one pixel is the game's timer's too)
        if (const int made = add(wiped(cap)); made > 0) {
            g_to.Set(row, kCapLeft - kMove, static_cast<uint16_t>((cell & 0xFE00) | made));
            g_to.Set(row, kCapRight + kMove, static_cast<uint16_t>((g_from.At(row, kCapRight) & 0xFE00) | made));
        }
    }
    std::array<uint8_t, 32 * 32> art;
    DrawTimer(Ram8(sfiii3::kClock), art);
    for (int row = 0; timer && row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            Char c;
            for (size_t i = 0; i < c.size(); i++) {
                c[i] = art[(static_cast<size_t>(row) * 8 + i / 8) * 32 + static_cast<size_t>(column) * 8 + i % 8];
            }
            if (const int made = add(wiped(c)); made > 0) {
                g_to.Set(row + 1, 22 + column, static_cast<uint16_t>((g_from.At(1, 22) & 0x3E00) | made));
            }
        }
    }
    // The top panel's place, to the pixel (shown_text.h). A line the round's wipe covers, here or where it comes from, shows
    // the wipe alone
    for (int column = 0; column < kColumns; column++) {
        g_to.Set(kEmptyRow, column, empty(kPanelRows));
    }
    uint8_t *moves = &g_to.bytes[native::kMoves];
    std::memcpy(moves, "MOVE", 4);
    for (int line = 0; line < 256; line++) {
        const int from = line + kUp;
        const bool panelLine = from < kPanelEnd && !lines[static_cast<size_t>(line % 8 * 8)] && !lines[static_cast<size_t>(from % 8 * 8)];
        moves[4 + line * 2] = static_cast<uint8_t>(panelLine ? from : line < kPanelEnd ? kEmptyRow * 8 + line % 8 : line);
        moves[5 + line * 2] = panelLine ? kIn : 0;
    }
    return g_to.bytes.data();
}
// In a drill only the super meters: no life bars, faces, timer or pop-ups (the user, 2026-12-30: nothing there says anything in a drill, the health
// comes back after every try and the clock stands). The drill's own bars are up there instead (solo_trials.cpp)
const uint8_t *Shown(const uint8_t *ss) {
    const uint8_t *placed = Placed(ss);
    if (!(g_solo.trialOn && g_solo.trialOn()) || Ram8(sfiii3::kMatchState) == 0) {
        return placed;
    }
    static decltype(g_from) drill;
    const bool meters = g_solo.trialSuper && g_solo.trialSuper(); // (a drill without a super has no use for them: the user, 2026-12-31)
    std::memcpy(drill.bytes.data(), placed, drill.bytes.size());
    for (int row = 0; row < 2 * kRows; row++) {
        for (int column = 0; (!meters || row % kRows < kMeterRow) && column < kColumns; column++) {
            drill.Set(row, column, 0x0020);
        }
    }
    return drill.bytes.data();
}
} // namespace

void SoloScreensBeforeFrame(); // solo_screens.cpp
bool WideNow(); // widescreen.cpp

void WideHudBeforeFrame() {
    const bool match = (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF) && Ram8(sfiii3::kMatchState) != 0;
    // (the match over, its fighters are let go while the stage still shows: the panel stays as it is until the winner's screen)
    static bool stays = false;
    stays = match || (stays && Ram8(sfiii3::kMatchState) == 9 && Ram8(0x020154A9) == 0);
    g_spread = stays && WideNow();
    native::g_shownText = Shown;
    SoloScreensBeforeFrame();
    // The ROUND and FIGHT! banners' lines and band: columns -7 to 393 of the board's picture, list priority 10, colours 0x7800-0x7BFF
    // (measured 2026-12-25 from the sprite list of a round's start)
    native::g_banner = g_spread ? native::Banner{10, 0x7800, 0x7C00, -7, 393} : native::Banner{};
    // Start pauses from a match's start to its last round's end: kMatchState 1-8 (measured: 1 the entrance, 2 the fight, 3-8 the
    // round's end; 9 after the match, where Start is the game's again: to continue)
    g_startPauses = [] {
        const int state = Ram8(sfiii3::kMatchState);
        return (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF) && state >= 1 && state <= 8;
    };
}

} // namespace cps3recomp
