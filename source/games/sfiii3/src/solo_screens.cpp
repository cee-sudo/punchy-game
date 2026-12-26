// SPDX-License-Identifier: GPL-3.0-only
// solo: character select, super art select, the next opponent and versus made to fill the widescreen picture. The game draws
// them for the board's 384 columns; here the frame's finished list of tiles is changed before it is drawn (raster.h,
// g_frameMade), for the CPU and the graphics card alike. The game's memory is not touched.
//
// Priorities, colour rows and places below: measured 2026-12-25 from the tile lists of those screens.
#include "game.h"
#include "raster.h"
#include "sfiii3.h"
#include "system.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <map>
#include <utility>
#include <vector>

namespace cps3recomp {
namespace {
using native::Frame;
using native::Tile;

constexpr int kBackground = 84;            // the background's tilemap
constexpr int kFaces = 62;                 // character select's faces
constexpr int kCursorFrom = 52, kCursorTo = 54; // the ring round the one chosen, and its 1P
constexpr int kShade = 26;                 // the dark over everything behind the next opponent
constexpr int kLine = 74, kLineColours = 0x11C0; // the white line under the name, and the spark at its end
constexpr int kFacesHome = 264, kFacesParked = 467; // the leftmost face's place: on show, and put away (45 columns still on a wide picture)

// The red band across the picture (FIRST STAGE, CONTINUE?, GAME OVER): its left end is slanted, over three tiles a row, then a
// tile of plain red. (Told by its pixels: the art is not always at the same place in the textures)
constexpr int kStageBanner = 25, kBannerColours = 0x1140;
constexpr int kSlopeHome = 63, kSlopeOut = 64; // (where the slant ends, the band at rest, and how far it is moved on)

bool Band(int priority, const Tile &t) {
    return priority == kStageBanner && t.mode == 0 && t.base == kBannerColours;
}
bool OneColour(const Tile &t, const uint8_t *textures) {
    const uint8_t *px = textures + t.source;
    return px[0] && std::all_of(px, px + 256, [&](uint8_t p) { return p == px[0]; });
}
// The tile's columns with something in them, on its middle line: the first, and past the last (equal: none)
std::pair<int, int> Drawn(const Tile &t, const uint8_t *textures) {
    const int y = (t.ey - t.sy) / 2, line = ((t.yIndex + y * t.dy) >> 16 & 15) * 16;
    int first = t.ex, last = t.ex;
    for (int x = t.sx; x < t.ex; x++) {
        if (textures[t.source + line + ((t.xBase + (x - t.sx) * t.dx) >> 16 & 15)]) {
            first = std::min(first, x);
            last = x + 1;
        }
    }
    return {first, last};
}

// kMatchState as the frame begins: 0 before a match, versus too; 1 from the black after versus (the entrance) to 8, the last
// round's end; 9 after it (measured frame by frame, 2026-12-25)
int g_state = 0;
constexpr int kMatchOver = 9;
// ... and its step (the next word): after the match 0 while the stage shows, 1 from the black before the winner's screen
constexpr uint32_t kMatchStep = 0x020154A9;
int g_step = 0;
constexpr uint32_t kGameStep = 0x02015438; // word: the one-player game's step (solo_flow.cpp)
constexpr int kAsksContinue = 7;

// Whether a tile is part of a red banner, its shadow, a name's box or the shade: what runs off the board's picture
bool RunsOff(int priority, const Tile &t) {
    if (priority == kShade || (t.mode != 0 && priority >= 71 && priority <= 74)) {
        return true;
    }
    return t.mode == 0 && (t.base == 0x1100 || t.base == 0x1140) && (priority == 25 || (priority >= 71 && priority <= 73));
}

// The tile's own column of pixels at `column`, repeated from `from` to `to`
Tile Repeated(const Tile &t, int column, int from, int to) {
    Tile r = t;
    r.xBase = t.xBase + (column - t.sx) * t.dx;
    r.dx = 0;
    r.sx = from;
    r.ex = to;
    return r;
}

// The dark over the stage as a super art begins: one flat sheet of tiles, only as wide as the board's picture (it began 64
// columns in at the left of the wider one: measured 2026-12-25, priority 71, blended). Made to reach both ends
void WidenDark(Frame &f, const uint8_t *textures) {
    struct Sheet {
        int count = 0, top = INT_MAX, bottom = 0, left = INT_MAX, right = 0;
        std::map<int, std::pair<size_t, size_t>> rows; // (by top line: the tile furthest left, and right)
    };
    std::map<std::pair<int, int>, Sheet> sheets; // (by priority and texture)
    for (size_t i = 0; i < f.tiles.size(); i++) {
        const Tile &t = f.tiles[i];
        if (t.mode == 0 || t.sx >= t.ex || f.tileFrom[i] != Frame::kFromObject) {
            continue;
        }
        Sheet &s = sheets[{f.tilePriority[i], t.source}];
        s.count++;
        s.top = std::min(s.top, t.sy), s.bottom = std::max(s.bottom, t.ey);
        s.left = std::min(s.left, t.sx), s.right = std::max(s.right, t.ex);
        auto [at, made] = s.rows.try_emplace(t.sy, i, i);
        if (t.sx < f.tiles[at->second.first].sx) {
            at->second.first = i;
        }
        if (t.ex > f.tiles[at->second.second].ex) {
            at->second.second = i;
        }
    }
    for (const auto &[key, s] : sheets) {
        if (s.count < 40 || s.bottom - s.top < 150 || s.right - s.left < 300 || (s.left <= 0 && s.right >= f.bufferWidth)) {
            continue; // (a shadow, an effect: not a sheet over the picture)
        }
        if (!OneColour(f.tiles[s.rows.begin()->second.first], textures)) {
            continue;
        }
        std::vector<std::pair<size_t, Tile>> more; // (each right after the tile it goes on from)
        for (const auto &[line, ends] : s.rows) {
            const Tile &first = f.tiles[ends.first], &last = f.tiles[ends.second];
            if (first.sx > 0) {
                more.push_back({ends.first, Repeated(first, first.sx, 0, first.sx)});
            }
            if (last.ex < f.bufferWidth) {
                more.push_back({ends.second, Repeated(last, last.ex - 1, last.ex, f.bufferWidth)});
            }
        }
        std::sort(more.begin(), more.end(), [](const auto &x, const auto &y) { return x.first > y.first; }); // (from the end: the places before stay)
        for (const auto &[i, t] : more) {
            f.tiles.insert(f.tiles.begin() + i + 1, t);
            f.tilePriority.insert(f.tilePriority.begin() + i + 1, uint8_t(f.tilePriority[i]));
            f.tileFrom.insert(f.tileFrom.begin() + i + 1, uint8_t(f.tileFrom[i]));
            if (i < f.tileObject.size()) {
                f.tileObject.insert(f.tileObject.begin() + i + 1, uint16_t(f.tileObject[i]));
            }
        }
        return; // (the places noted are no longer right for another)
    }
}

// ---- Character select as the Solo Edition has it ----
// The game goes on as ever under it: its portraits and faces are its own, drawn again over a backdrop and a band of ours; its
// banners, names, rings and super art plates are left out, and ours (port/solo_menu.cpp) say the same in their place.
// Places and priorities: measured 2026-12-25
constexpr int kPortraitFrom = 75, kPortraitTo = 77, kClockDigits = 14, kClockWord = 70, kClockWordTwo = 69, kBackdropTwo = 76, kSelectBanner = 73;
constexpr uint32_t kSelectRow[2] = {0x020154CF, 0x020154D1}, kSelectColumn[2] = {0x0201566B, 0x0201566D}; // (Grouflon's 3rd_training_lua)
constexpr int kRingTwo = 55, kRingOne = 56; // the two rings, which the game shows every other frame while there are both
constexpr int kFacesIn = 8;           // (the band's middle is so far left of the faces' own: measured on both selects, 2026-12-25)
constexpr int kVersus = 15;          // the versus screen's VS
constexpr int kFaceLeft = 259;       // the faces' leftmost tile, one player, in the wide picture
constexpr int kColumnX = 41, kColumnY = -9, kRowX = 12, kRowY = -25; // from a face to the next column's, the next row's up
SoloSelect g_view;
std::vector<Tile> g_faces, g_portraits, g_vs, g_grade, g_rings[2];
bool g_ours = false; // (the versus screen's two are drawn from the menus' own: the game has the opponent 64 lines lower than the player, and cut off there)
double g_white = 0; // (how far the picture has gone to white: the flash as the versus screen comes)
int g_frames = 0, g_path = -1000, g_seen = -100, g_began = 0, g_arts = -1, g_changed[2] = {}, g_facesBy = 0;

const char *FaceKey(int row, int column) { // (rows from the lowest; each checked against the game's own name for it)
    static constexpr const char *kKeys[7][3] = {{"", "yang", "ken"}, {"alex", "twelve", "hugo"}, {"sean", "makoto", "elena"}, {"ibuki", "chunli", "dudley"},
                                                {"necro", "q", "oro"}, {"urien", "remy", "ryu"}, {"gouki", "yun", ""}};
    return row < 7 && column < 3 ? kKeys[row][column] : "";
}
// Our own cursor. The game's faces are on a board of 7 rows of 3 that leans; ours are a grid (kSoloGrid), so at character select
// the stick is kept from the game, and to go to a fighter its cursor is put beside them and moved there by one press:
// it does the rest as ever (the sound, the fighter loaded). Never in a fight: only while a cursor is choosing
struct Steer {
    int hold = 0, wait = 0, picked = 0; // (frames the stick is held, frames left alone, frames since random was chosen)
    uint16_t button = 0;                // (what chose it)
    int to = -1;                        // (the place it is on its way to: sent again until it is there, the game not always listening)
    bool random = false, began = false;
} g_steer[2];
// A picture part of the way to white, where it is no longer as it was
void Whiten(uint32_t *pixels, const std::vector<uint32_t> *was, size_t count) {
    for (size_t i = 0; g_white > 0.02 && i < count; i++) {
        if (!was || (*was)[i] != pixels[i]) {
            uint32_t out = 0;
            for (int shift = 0; shift < 24; shift += 8) {
                const int c = static_cast<int>(pixels[i] >> shift & 0xFF);
                out |= static_cast<uint32_t>(c + (255 - c) * g_white) << shift;
            }
            pixels[i] = out;
        }
    }
}
// The fighters' portraits with a clean edge. (They were drawn for the board's orange backdrop, with a ragged pale edge to suit
// it: on ours each gets an even dark line, with the edge's single bumps off and its single notches filled.) `back`: the picture
// without them, or none
std::vector<uint32_t> g_back;
void CleanEdges(uint32_t *pixels, int width, int height, const uint16_t *colours, const uint8_t *textures, const uint32_t *back) {
    static std::vector<uint32_t> shape[2];
    static std::vector<uint8_t> in, was;
    const size_t dots = static_cast<size_t>(width) * height;
    uint32_t dark = 0x04030A;
    Whiten(&dark, nullptr, 1);
    for (int which = 0; which < 2; which++) { // (each on its own: where they meet, both keep their edge)
        shape[which].assign(dots, 0);
        for (const Tile &t : g_portraits) {
            if (t.producer == which) {
                native::DrawTile(t, textures, colours, shape[which].data(), width, height, 0, 0, 256, 1);
            }
        }
    }
    for (int which = 0; which < 2; which++) {
        in.assign(dots, 0);
        for (size_t i = 0; i < dots; i++) {
            in[i] = shape[which][i] != 0;
        }
        const auto at = [&](const std::vector<uint8_t> &m, int x, int y) { // (past the picture's ends it goes on)
            return m[static_cast<size_t>(std::clamp(y, 0, height - 1)) * width + std::clamp(x, 0, width - 1)] != 0;
        };
        const auto round = [&](const std::vector<uint8_t> &m, int x, int y) {
            return at(m, x - 1, y) + at(m, x + 1, y) + at(m, x, y - 1) + at(m, x, y + 1);
        };
        // (which of the two is in front here: the later one in the list)
        const bool front = !g_portraits.empty() && (g_portraits.back().producer != 0) == (which == 1);
        const auto hidden = [&](size_t i) { return !front && shape[1 - which][i]; };
        if (back) {
            for (int pass = 0; pass < 2; pass++) {
                was = in;
                for (int y = 0; y < height; y++) {
                    for (int x = 0; x < width; x++) {
                        const size_t i = static_cast<size_t>(y) * width + x;
                        const int near = round(was, x, y);
                        if (was[i] && near <= 1) {
                            in[i] = 0;
                            pixels[i] = hidden(i) || shape[1 - which][i] ? pixels[i] : back[i];
                        } else if (!was[i] && near >= 3) {
                            in[i] = 1;
                            pixels[i] = hidden(i) ? pixels[i] : dark;
                        }
                    }
                }
            }
        }
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const size_t i = static_cast<size_t>(y) * width + x;
                if (in[i] && !hidden(i) && round(in, x, y) < 4) {
                    pixels[i] = dark;
                }
            }
        }
    }
}
// (--make-portraits, port/solo_portraits.cpp: each fighter's portrait as the cursor rests on it, for our own screens: 512 x 288 pixels,
// the screen's at 64, 32, nothing where it is not)
void KeepPortrait(const uint16_t *colours, const uint8_t *textures) {
    if (!g_solo.portraitDrawn || (g_view.side[0].state != 2 && !g_view.versus) || g_view.side[0].since != 25) {
        return;
    }
    // (the small faces, once: 44 x 44 round the middle of each, by the places measured above)
    static bool faces = false;
    if (!faces && !g_faces.empty() && g_view.faces) {
        faces = true;
        constexpr uint32_t kNone = 0x01FF00FF; // (nothing there: black is a colour of theirs)
        std::vector<uint32_t> all(512 * 288, kNone);
        for (const Tile &t : g_faces) {
            native::DrawTile(t, textures, colours, all.data(), 512, 288, 0, 32, 256, 0);
        }
        for (int row = 0; row < 7; row++) {
            for (int column = 0; column < 3; column++) {
                const char *key = FaceKey(row, column);
                const int cx = g_view.left - g_facesBy - kFacesIn + column * kColumnX + (row - 1) * kRowX + 21, cy = 32 + (g_view.two ? 154 : 138) + column * kColumnY + (row - 1) * kRowY + 14;
                if (*key) {
                    std::vector<uint32_t> face;
                    for (int y = cy - 22; y < cy + 22; y++) {
                        for (int x = cx - 22; x < cx + 22; x++) {
                            const uint32_t was = x >= 0 && x < 512 && y >= 0 && y < 288 ? all[static_cast<size_t>(y) * 512 + x] : kNone, c = was == kNone ? 0 : was | 0xFF000000u;
                            face.push_back(c);
                        }
                    }
                    g_solo.portraitDrawn(key, face, true);
                }
            }
        }
    }
    std::vector<uint32_t> out(512 * 288, 0);
    for (const Tile &t : g_portraits) {
        if (!t.producer) {
            native::DrawTile(t, textures, colours, out.data(), 512, 288, 64, 32, 256, 0);
        }
    }
    g_solo.portraitDrawn(g_view.side[0].key, out, false);
}
bool g_whole = false; // (character select is all our own: SelectOver)
void SelectUnder(uint32_t *pixels, int width, int height, const uint16_t *colours, const uint8_t *textures) {
    if (g_whole && !g_solo.portraitDrawn && !g_view.versus && g_view.winner < 0) { // (all of it is drawn over this)
        return;
    }
    g_solo.selectGround(g_view, pixels, width, height);
    g_white = 0;
    static bool flashed = false; // (the versus screen shows for some frames before its flash begins: white from the first one here)
    flashed = g_view.versus && (flashed || g_view.side[0].since > 12);
    if (g_view.versus && !g_portraits.empty()) { // (the game's own flash is in its colours: the darkest of a portrait's tells how far it is)
        int darkest = 31;
        for (const Tile &t : g_portraits) {
            for (int i = 0; i < 256; i += 3) {
                if (const uint8_t texel = textures[t.source + i]) {
                    const uint16_t c = colours[(t.base | texel) & 0x1FFFF];
                    darkest = std::min({darkest, c & 31, c >> 5 & 31, c >> 10 & 31});
                }
            }
        }
        g_white = std::clamp((darkest - 1) / 30.0, 0.0, 1.0);
        flashed = flashed || g_white > 0.9;
        g_white = flashed ? g_white : 1;
        if (g_ours) {
            g_solo.versusFighters(g_view, pixels, width, height);
        }
        Whiten(pixels, nullptr, static_cast<size_t>(width) * height);
    }
    uint32_t shape = 0x030A8A, blue = 0x6E3C16; // (the player's red, the opponent's blue)
    Whiten(&shape, nullptr, 1);
    Whiten(&blue, nullptr, 1);
    for (const Tile &t : g_portraits) { // (each fighter's shape again behind it, to the right)
        if (g_view.versus && g_ours) {
            break;
        }
        native::DrawTile(t, textures, colours, pixels, width, height, 9, 0, 256, t.producer ? blue : shape);
    }
    g_back.assign(pixels, pixels + static_cast<size_t>(width) * height);
    KeepPortrait(colours, textures);
}
void SelectOver(uint32_t *pixels, int width, int height, const uint16_t *colours, const uint8_t *textures) {
    g_whole = !g_view.versus && g_view.winner < 0 && g_solo.selectScreen && g_solo.selectScreen(g_view, pixels, width, height);
    if (g_whole) {
        return;
    }
    if (!g_view.versus || !g_ours) {
        CleanEdges(pixels, width, height, colours, textures, g_back.data());
    }
    g_solo.selectBand(g_view, pixels, width, height);
    if (!g_faces.empty()) {
        static std::vector<uint32_t> bright;
        bright.assign(pixels, pixels + static_cast<size_t>(width) * height);
        for (const Tile &t : g_faces) {
            native::DrawTile(t, textures, colours, pixels, width, height, g_facesBy, 0, 190, 0);
            native::DrawTile(t, textures, colours, bright.data(), width, height, g_facesBy, 0, 256, 0);
        }
        // The game's own ring round the one chosen, in our gold: from its light's darkest to its brightest. What is inside it is lit
        static std::vector<uint32_t> ring;
        for (int which = 0; which < 2; which++) {
            if (g_view.side[which].state != 2) {
                continue;
            }
            ring.assign(static_cast<size_t>(width) * height, 0);
            for (const Tile &t : g_rings[which]) {
                native::DrawTile(t, textures, colours, ring.data(), width, height, g_facesBy, 0, 256, 0);
            }
            for (int y = 0; y < height; y++) {
                const uint32_t *line = ring.data() + static_cast<size_t>(y) * width;
                uint32_t *out = pixels + static_cast<size_t>(y) * width;
                int from = 0, to = width - 1;
                while (from < width && !line[from]) {
                    from++;
                }
                while (to > from && !line[to]) {
                    to--;
                }
                for (int x = from; x <= to; x++) {
                    out[x] = bright[static_cast<size_t>(y) * width + x];
                    if (const uint32_t c = line[x]) {
                        const int light = static_cast<int>((c & 0xFF) + (c >> 8 & 0xFF) + (c >> 16 & 0xFF)) / 3;
                        out[x] = which ? (light < 45 ? 0xA8602A : light < 70 ? 0xC68A50 : light < 95 ? 0xCBAA88 : light < 120 ? 0xDCD0C4 : 0xFFFFFF) : light < 45 ? 0x0668E0 : light < 85 ? 0x0898F4 : light < 125 ? 0x08C3FB : light < 160 ? 0x6CD8FB : 0xD0F8FF;
                    }
                }
            }
        }
    }
    static std::vector<uint32_t> was;
    was.assign(pixels, pixels + static_cast<size_t>(width) * height);
    g_solo.selectWords(g_view, pixels, width, height);
    Whiten(pixels, &was, was.size());
    for (const Tile &t : g_vs) {
        native::DrawTile(t, textures, colours, pixels, width, height, 0, 0, 256, 0);
    }
}
// The winner's screen: the portrait over our backdrop, our words, and the game's own of the winner over them
void WinnerOver(uint32_t *pixels, int width, int height, const uint16_t *colours, const uint8_t *textures) {
    CleanEdges(pixels, width, height, colours, textures, g_back.data());
    if (g_solo.sparringOn && g_solo.sparringOn()) { // (only the winner: the page after the match comes in beside them, and says the rest)
        return;
    }
    g_solo.selectWords(g_view, pixels, width, height);
    for (const Tile &t : g_vs) {
        native::DrawTile(t, textures, colours, pixels, width, height, 0, 0, 256, 0);
    }
    if (g_view.age < 30) {
        return;
    }
    // The player's grade, the game's own, at the top left in our colours: silver, gold bars, red for its purple and green
    constexpr int kUp = -66, kTop = 97 + kUp, kEnd = 263; // (its top line, and the end of the ring round the letter)
    static std::vector<uint32_t> grade;
    grade.assign(static_cast<size_t>(width) * height, 0);
    for (const Tile &t : g_grade) {
        native::DrawTile(t, textures, colours, grade.data(), width, height, 0, kUp, 256, 0);
    }
    const auto between = [](int amount, int from, int to) { return static_cast<uint32_t>(from + (to - from) * amount / 255); };
    for (size_t i = static_cast<size_t>(kTop) * width; i < grade.size(); i++) {
        if (const uint32_t c = grade[i] & 0xFFFFFF; c && i % width < kEnd) {
            const int r = static_cast<int>(c & 255), g = static_cast<int>(c >> 8 & 255), b = static_cast<int>(c >> 16);
            if (b > r + 40) { // (purple, to white through the letter's edge)
                pixels[i] = between(g, 200 * b / 248, 250) | between(g, 16, 246) << 8 | between(g, 4, 244) << 16;
            } else if (r > b + 100) {
                pixels[i] = 0x08C3FB;
            } else { // (green, to white)
                pixels[i] = between(r, 120, 250) | between(r, 8, 246) << 8 | between(r, 4, 244) << 16;
            }
        }
    }
}
void Ground(uint32_t *pixels, int width, int height, const uint16_t *, const uint8_t *) {
    g_solo.selectGround(g_view, pixels, width, height);
}
const char *ChosenKey(int number) { // (kChosen's numbers)
    static constexpr const char *kKeys[] = {"gill", "alex", "ryu", "yun", "dudley", "necro", "hugo", "ibuki", "elena", "oro", "yang", "ken", "sean", "urien", "gouki", "gouki", "chunli", "makoto", "q", "twelve", "remy"};
    return number >= 0 && number < static_cast<int>(std::size(kKeys)) ? kKeys[number] : "";
}
void Result(std::string &me, std::string &them, int &won, int &lost) {
    me = ChosenKey(Ram8(sfiii3::kChosen[0])), them = ChosenKey(Ram8(sfiii3::kChosen[1]));
    won = Ram8(sfiii3::kRoundsWon[0]), lost = Ram8(sfiii3::kRoundsWon[1]);
}
[[maybe_unused]] const bool g_resultReady = [] {
    g_solo.result = Result;
    return true;
}();
// The next opponent's pink bar and blue diamonds in our menus' colours. (Their flat colours, 0x3000F8 and 0xF89000
// blue first, with the four the chosen diamond's edge runs through, are in nothing else on that screen but a few dots: measured 2026-12-25)
void NextOver(uint32_t *pixels, int width, int height, const uint16_t *colours, const uint8_t *textures) {
    g_white = 0;
    for (int y = 28; y < std::min(height, 198); y++) {
        const int in = y - 97; // (the bar: 32 lines from 97)
        const uint32_t bar = 0x020FC4, diamond = y % 104 < 62 ? 0x9C5725 : 0x824618;
        for (uint32_t *p = pixels + static_cast<size_t>(y) * width, *end = p + width; p < end; p++) {
            switch (*p & 0xFFFFFF) {
                case 0x3000F8: *p = in >= 0 && in < 32 ? bar : *p; break;
                case 0xF89000: *p = diamond; break;
                case 0xF89800: *p = 0xC68A50; break;
                case 0xF8A800: *p = 0xCBAA88; break;
                case 0xF8C000: *p = 0xDCD0C4; break;
                case 0xF8F000: *p = 0xFAF6F4; break;
            }
        }
    }
}
// No clock outside the fights: the game's own count (select, the super arts, the next opponent) held where it stands, so that
// nothing is ever chosen for the player. It is one number in two digits, taken down by one each second (measured 2026-12-25)
constexpr uint32_t kSelectClock = 0x020154FB;
void HoldClock() {
    static int held = -1;
    const int now = Ram8(kSelectClock);
    const auto count = [](int digits) { return (digits >> 4) * 10 + (digits & 15); };
    if (held > 0 && count(held) - count(now) == 1) {
        SetRam8(kSelectClock, static_cast<uint8_t>(held));
    } else {
        held = now;
    }
}
// Whether the frame is character select's, and so made ours
bool Select(Frame &f) {
    if (!g_solo.selectGround) {
        return false;
    }
    const auto state = [](int p) { return static_cast<int>(Ram8(sfiii3::kSelectState[p])); };
    const bool choosing = (state(0) >= 1 && state(0) <= 4) || (state(1) >= 1 && state(1) <= 4);
    bool clock = false, banner = false, next = false, first = false, second = false;
    int faces = INT_MAX;
    for (size_t i = 0; i < f.tiles.size(); i++) {
        if (f.tileFrom[i] == Frame::kFromObject && f.tiles[i].sx < f.tiles[i].ex) {
            const int priority = f.tilePriority[i];
            clock |= priority == kClockWord || priority == kClockWordTwo;
            banner |= priority == kSelectBanner;
            next |= priority == kShade;
            first |= priority == kPortraitTo;
            second |= priority == kPortraitFrom;
            faces = priority == kFaces ? std::min(faces, f.tiles[i].sx) : faces;
        }
    }
    if (static const bool told = getenv("SOLO_SCREENS_LOG") != nullptr; told && g_frames % 20 == 0) { // (the checks: what the screen is made of)
        std::map<int, int> had;
        for (size_t i = 0; i < f.tiles.size(); i++) {
            had[f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : 84] += f.tiles[i].sx < f.tiles[i].ex;
        }
        fprintf(stderr, "screen %d: match %d step %d, choosing %d %d:", g_frames, g_state, g_step, state(0), state(1));
        for (const auto &[priority, count] : had) {
            fprintf(stderr, " %d", count ? priority : -priority);
        }
        fprintf(stderr, "\n");
    }
    // (the versus screen only on the way from select or the next opponent: the winner's screen has the same two portraits)
    if (choosing || next) {
        g_path = g_frames;
    }
    if (next && !second && !choosing && state(0) == 5) { // (the next opponent, over our backdrop: the rest is the game's)
        native::g_pictures.under = Ground;
        native::g_pictures.over = NextOver;
        for (size_t i = 0; i < f.tiles.size(); i++) {
            if (f.tileFrom[i] != Frame::kFromObject || f.tilePriority[i] == kFaces || f.tilePriority[i] == 34 || f.tilePriority[i] == 35 || (f.tilePriority[i] <= kClockDigits + 4 && f.tiles[i].sy >= 184)) { // (the last: its clock, at the foot)
                f.tiles[i].ex = f.tiles[i].sx = 0;
            }
        }
        return false;
    }
    const bool versus = !choosing && !clock && first && second && g_frames - g_path < 60;
    if (g_view.versus && !versus && g_ours && g_frames - g_seen <= 6) { // (leaving, it is taken apart for some frames as the wipe begins: ours as it was)
        for (Tile &t : f.tiles) {
            t.ex = t.sx = 0;
        }
        native::g_pictures.under = SelectUnder;
        native::g_pictures.over = SelectOver;
        return true;
    }
    const bool leaving = clock && g_frames - g_path < 60 && (banner || state(1) == 5) && (state(0) == 5 || state(1) == 5);
    if (!versus && !choosing && !leaving) {
        return false;
    }
    g_path = g_frames;
    if (g_frames - g_seen > 20) {
        g_began = g_frames;
        g_view = {};
        g_arts = -1;
    }
    g_seen = g_frames;
    g_view.age = g_frames - g_began;
    g_view.two = state(1) >= 1 || versus;
    if (versus != g_view.versus) {
        g_changed[0] = g_changed[1] = g_frames;
    }
    g_view.versus = versus;
    g_view.winner = -1;
    bool arts = false;
    for (int p = 0; p < 2; p++) {
        auto &side = g_view.side[p];
        const int row = Ram8(kSelectRow[p]), column = Ram8(kSelectColumn[p]), art = std::min<int>(Ram8(versus ? sfiii3::kArt[p] : sfiii3::kSelectArt[p]), 2);
        const char *key = versus ? ChosenKey(Ram8(sfiii3::kChosen[p])) : FaceKey(row, column);
        const int now = versus ? 5 : state(p);
        if (key != side.key || art != side.art || (now >= 3) != (side.state >= 3)) {
            g_changed[p] = g_frames;
        }
        side.random = now == 2 && g_steer[p].random;
        side.state = now, side.key = key, side.art = art, side.since = g_frames - g_changed[p];
        arts |= side.state == 3 || side.state == 4;
        // (its face: from the lowest row's leftmost, one row up being kFaceLeft)
        side.faceX = column * kColumnX + (row - 1) * kRowX + 21;
        side.faceY = (g_view.two ? 154 : 138) + column * kColumnY + (row - 1) * kRowY + 14;
    }
    g_arts = arts ? (g_arts < 0 ? g_frames : g_arts) : -1;
    g_view.artAge = arts ? g_frames - g_arts : 0;
    // The faces: ours come in from the right, and stand further right with one player, who needs no room for another there
    const double in = 1 - std::min(1.0, std::max(0, g_view.age - 12) / 16.0);
    g_view.faces = faces != INT_MAX && !arts;
    g_view.band = faces != INT_MAX && !versus && !(g_view.two && arts);
    const int by = (g_view.two ? 0 : 24) + static_cast<int>(in * in * f.width * 0.6);
    g_facesBy = by - kFacesIn;
    const int home = faces == INT_MAX ? kFaceLeft : faces;
    g_view.left = home + by;
    for (auto &side : g_view.side) {
        side.faceX += g_view.left;
    }
    g_ours = versus && g_solo.versusFighters && g_solo.versusFighters(g_view, nullptr, f.width, 224);
    g_faces.clear();
    g_portraits.clear();
    g_vs.clear();
    for (int which = 0; which < 2; which++) {
        const int ring = which ? kRingTwo : kRingOne;
        const auto its = [&](size_t i) { return f.tileFrom[i] == Frame::kFromObject && f.tilePriority[i] == ring && f.tiles[i].sx < f.tiles[i].ex; };
        for (size_t i = 0, any = 0; i < f.tiles.size(); i++) {
            if (its(i)) {
                if (!any++) {
                    g_rings[which].clear();
                }
                g_rings[which].push_back(f.tiles[i]);
            }
        }
    }
    for (size_t i = 0; i < f.tiles.size(); i++) {
        Tile &t = f.tiles[i];
        const int priority = f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : -1;
        if (priority >= kPortraitFrom && priority <= kPortraitTo && !(g_view.two && priority == kBackdropTwo)) {
            if (t.sx < t.ex) { // (with two: 77 the first one's, 75 the second's, and 76 a piece of the game's backdrop between)
                g_portraits.push_back(t);
                g_portraits.back().producer = priority == kPortraitFrom;
            }
            if (g_ours) {
                t.ex = t.sx = 0;
            }
        } else {
            if (priority == kVersus && versus && t.sx < t.ex) {
                g_vs.push_back(t);
            }
            if (priority == kFaces && !versus && g_view.faces && t.sx < t.ex) {
                g_faces.push_back(t);
            }
            t.ex = t.sx = 0;
        }
    }
    native::g_pictures.under = SelectUnder;
    native::g_pictures.over = SelectOver;
    return true;
}

// Whether the frame is the winner's screen, and so made ours. (Its name 66 with its shadow 67, WINNER and the line 68, what the
// winner says 35 over a shade 70, the portrait 72: measured 2026-12-25)
bool Winner(Frame &f) {
    constexpr int kGradeFrom = 57, kGradeTo = 60, kWords = 68, kName = 66, kSays = 35, kItsPortrait = 72, kLast = 74;
    if (!g_solo.selectWords || g_state != kMatchOver || Ram16(kGameStep) == kAsksContinue) {
        return false;
    }
    bool over = false, portrait = false, grade = false; // (over: a red band is on it, it is another screen's)
    for (size_t i = 0; i < f.tiles.size(); i++) {
        if (f.tileFrom[i] == Frame::kFromObject && f.tiles[i].sx < f.tiles[i].ex) {
            over |= f.tilePriority[i] == kStageBanner;
            grade |= f.tilePriority[i] == kWords && f.tiles[i].sy < 100;
            portrait |= f.tilePriority[i] == kItsPortrait;
        }
    }
    if (over || !portrait) {
        return false;
    }
    if (g_view.winner < 0 || g_frames - g_seen > 20) {
        g_view = {};
        g_view.winner = Ram8(sfiii3::kRoundsWon[1]) > Ram8(sfiii3::kRoundsWon[0]);
        g_view.side[g_view.winner].key = ChosenKey(Ram8(sfiii3::kChosen[g_view.winner]));
        g_began = g_frames;
    }
    g_seen = g_frames;
    g_view.age = g_frames - g_began;
    g_portraits.clear();
    g_vs.clear();
    g_grade.clear();
    for (size_t i = 0; i < f.tiles.size(); i++) {
        Tile &t = f.tiles[i];
        const int priority = f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : kBackground;
        // (the grade's frame: the lines of tiles from 90 to 153, without WINNER above and the long line to the right)
        if (t.sx < t.ex && ((priority >= kGradeFrom && priority <= kGradeTo) || (grade && priority == kWords && t.mode == 0 && t.sy >= 88 && t.sy < 152 && t.sx < 264))) {
            g_grade.push_back(t);
        }
        if (priority == kItsPortrait && t.sx < t.ex) {
            g_portraits.push_back(t);
            g_portraits.back().producer = g_view.winner == 1;
        } else if (priority == kSays && t.sx < t.ex) {
            g_vs.push_back(t);
            t.ex = t.sx = 0;
        } else if (priority > kLast || (priority >= kGradeFrom && priority < kItsPortrait)) {
            t.ex = t.sx = 0;
        }
    }
    native::g_pictures.under = SelectUnder;
    native::g_pictures.over = WinnerOver;
    return true;
}

void FrameMade(Frame &f, int margin, const uint8_t *textures) {
    native::g_pictures.under = native::g_pictures.over = nullptr;
    if (margin <= 0 || f.tilePriority.size() != f.tiles.size() || f.tileFrom.size() != f.tiles.size()) {
        return;
    }
    if (static const bool told = getenv("SOLO_TIMES") != nullptr; told) {
        fprintf(stderr, "made %d: state %d step %d, seen %d, tiles %d, cursor %d %s\n", g_frames, g_state, g_step, g_frames - g_seen, static_cast<int>(f.tiles.size()), g_view.side[0].since, g_view.side[0].key);
    }
    if (g_state != 0) {
        WidenDark(f, textures);
    }
    if (!FeatureOn("wide_hud")) {
        return;
    }
    // Only on these screens, never a stage: not while a match is on, from the fighters' entrance to the last round's end; after
    // it only from the winner's screen on (the stage still shows at first); and only with one tilemap, of the background's
    // priority. (That alone is not enough: 7 of the stages have one tilemap. Measured on every stage, 2026-12-25)
    if (g_state != 0 && (g_state != kMatchOver || g_step == 0)) {
        return;
    }
    // (as the versus screen leaves, its background is no longer as looked for below for three frames: measured 2026-12-26)
    const bool leaving = g_view.versus && g_frames - g_seen <= 6;
    int map = -1;
    for (size_t i = 0; i < f.tiles.size(); i++) {
        const int from = f.tileFrom[i];
        if (from < Frame::kFromObject) {
            if (!leaving && (f.tilePriority[i] != kBackground || (map >= 0 && from != map))) {
                return;
            }
            map = from;
        }
    }
    if (map < 0) {
        return;
    }
    if (static const char *only = getenv("SOLO_LAYERS"); only) { // (the checks: only the tiles of these priorities, ",62,53,")
        static std::map<int, int> seen;
        for (size_t i = 0; i < f.tiles.size(); i++) {
            const int p = f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : 84;
            if (!seen[p * 4 + f.tiles[i].mode]++) {
                fprintf(stderr, "layer %d mode %d base %X at %d,%d\n", p, f.tiles[i].mode, f.tiles[i].base, f.tiles[i].sx, f.tiles[i].sy);
            }
            char name[16];
            snprintf(name, sizeof(name), ",%d,", p);
            if (!strstr(only, name)) {
                f.tiles[i].ex = f.tiles[i].sx = 0;
            }
        }
        return;
    }
    if (Select(f) || Winner(f)) {
        return;
    }
    // The continue screen in a run from the menus: only the winner in the dark, behind our own page (solo_flow.cpp). Its word,
    // clock and small print left out (priorities 0 and 17-26: measured 2026-12-25)
    if (g_state == kMatchOver && Ram16(kGameStep) == kAsksContinue && g_solo.playing && g_solo.playing()) {
        for (size_t i = 0; i < f.tiles.size(); i++) {
            if (f.tileFrom[i] == Frame::kFromObject && f.tilePriority[i] <= 26) {
                f.tiles[i].ex = f.tiles[i].sx = 0;
            }
        }
    }
    const int width = f.width, left = margin, right = width - margin;
    // Each row's ends, and the faces' leftmost
    std::map<std::pair<int, int>, std::pair<int, int>> ends; // (priority and mode, top line: first column, last)
    int faces = INT_MAX;
    std::map<int, int> whole; // (the red band's rows: where each becomes plain red)
    for (size_t i = 0; i < f.tiles.size(); i++) {
        const Tile &t = f.tiles[i];
        const int priority = f.tilePriority[i];
        if (f.tileFrom[i] != Frame::kFromObject) {
            continue;
        }
        if (priority == kFaces) {
            faces = std::min(faces, t.sx);
        }
        if (Band(priority, t) && OneColour(t, textures)) {
            auto [at, made] = whole.try_emplace(t.sy, t.sx);
            at->second = std::min(at->second, t.sx);
        }
        // (what is drawn of it: a shade's first tile can begin with empty columns)
        const auto [from, to] = t.mode != 0 ? Drawn(t, textures) : std::pair{t.sx, t.ex};
        if (from < to) {
            auto [at, made] = ends.try_emplace({priority * 4 + t.mode, t.sy}, from, to);
            at->second = {std::min(at->second.first, from), std::max(at->second.second, to)};
        }
    }
    // (put away, the faces go on past the wider picture's edge: moved further the further they have gone)
    const int away = faces != INT_MAX && faces > kFacesHome ? (faces - kFacesHome) * (width - kFacesParked + 4) / (kFacesParked - kFacesHome) : 0;

    // (its slanted end goes on to the left as the banner slides in, until it is past the picture's edge and the band whole)
    int slopeEnd = 0;
    for (const auto &[line, x] : whole) {
        slopeEnd = std::max(slopeEnd, x);
    }
    const int slope = whole.empty() ? 0 : std::clamp(kSlopeOut * (width - slopeEnd) / (width - kSlopeHome), 0, kSlopeOut);

    static thread_local std::vector<Tile> tiles;
    static thread_local std::vector<uint8_t> priorities, froms;
    static thread_local std::vector<uint16_t> objects;
    tiles.clear();
    priorities.clear();
    froms.clear();
    objects.clear();
    size_t i = 0;
    const auto add = [&](const Tile &t) {
        if (t.sx < t.ex) {
            tiles.push_back(t);
            priorities.push_back(f.tilePriority[i]);
            froms.push_back(f.tileFrom[i]);
            objects.push_back(i < f.tileObject.size() ? f.tileObject[i] : Frame::kNoObject);
        }
    };
    for (; i < f.tiles.size(); i++) {
        Tile t = f.tiles[i];
        const int priority = f.tilePriority[i];
        if (f.tileFrom[i] >= Frame::kFromFill) {
            continue; // (a stage's end filled: raster.h, SetFillEnds; the background is filled here)
        }
        if (f.tileFrom[i] != Frame::kFromObject) {
            // The background: only as wide as the board's picture. Past each end its own columns again, mirrored about it
            if (priority != kBackground) {
                add(t);
                continue;
            }
            const int from = std::max(t.sx, left), to = std::min(t.ex, right);
            if (from >= to) {
                continue;
            }
            Tile inside = t;
            inside.xBase += (from - t.sx) * t.dx;
            inside.sx = from;
            inside.ex = to;
            add(inside);
            for (const int edge : {left, right}) {
                Tile m = inside; // (column x shows column 2 * edge - 1 - x)
                m.sx = std::max(2 * edge - to, 0);
                m.ex = std::min(2 * edge - from, width);
                if (m.sx < m.ex && (edge == left ? m.ex <= left : m.sx >= right)) {
                    m.xBase = inside.xBase + (2 * edge - 1 - m.sx - from) * inside.dx;
                    m.dx = -inside.dx;
                    add(m);
                }
            }
            continue;
        }
        if ((priority == kFaces || (priority >= kCursorFrom && priority <= kCursorTo && t.mode == 0)) && away) {
            t.sx += away;
            t.ex = std::min(t.ex + away, width);
            add(t);
            continue;
        }
        if (const auto from = whole.find(t.sy); Band(priority, t) && slope && from != whole.end() && t.sx <= from->second) {
            if (t.sx == from->second) {
                Tile band = t;
                band.sx = std::max(t.sx - slope, 0);
                band.dx = 0;
                add(band);
                continue;
            }
            t.sx -= slope;
            t.ex -= slope;
            if (t.sx < 0) {
                t.xBase -= t.sx * t.dx;
                t.sx = 0;
            }
            add(t);
            continue;
        }
        const auto row = ends.find({priority * 4 + t.mode, t.sy});
        if (row == ends.end()) {
            add(t); // (nothing in the whole row)
            continue;
        }
        const int first = row->second.first, last = row->second.second;
        if (priority == kLine && t.mode == 0 && t.base == kLineColours) {
            // The line from end to end, its spark at the picture's end
            if (t.sx <= left + 2 && t.sx > 0) {
                add(Repeated(t, t.sx, 0, t.sx));
            }
            if (last >= right && t.ex == last) {
                const int by = width - last;
                t.sx += by;
                t.ex += by;
            } else if (last >= right && t.ex >= last - (t.ex - t.sx) && t.ex < last) {
                add(Repeated(t, t.ex - 1, t.ex, t.ex + width - last));
            }
            add(t);
            continue;
        }
        add(t);
        // (a shade over the whole of the board's picture, of whatever priority: the new rival's)
        const bool shade = t.mode != 0 && first <= left + 2 && last >= right - 7;
        if (shade || RunsOff(priority, t)) {
            if (t.sx <= first && t.ex > first && first > 0 && first <= left + 2) {
                add(Repeated(t, first, 0, first));
            }
            if (t.sx < last && t.ex >= last && last < width && last >= right - 7) {
                add(Repeated(t, last - 1, last, width));
            }
        }
    }
    f.tiles.swap(tiles);
    f.tilePriority.swap(priorities);
    f.tileFrom.swap(froms);
    f.tileObject.swap(objects);
}
} // namespace

void SoloScreensBeforeFrame() {
    g_state = Ram8(sfiii3::kMatchState);
    g_step = Ram8(kMatchStep);
    g_frames++;
    native::g_pictures.whole = g_solo.selectGround && FeatureOn("wide_hud") && (g_state == 0 || (g_state == kMatchOver && g_step != 0));
    static const bool checked = getenv("SOLO_HOLD_CLOCK") != nullptr; // (sf3.py hashcheck: that it changes no fight)
    if (native::g_pictures.whole && (checked || (g_solo.playing && g_solo.playing()))) {
        HoldClock();
    }
    native::g_frameMade = FrameMade;
    // A stage's layers whose art ends short of the wider picture at the stage's ends: their own end again, not black
    native::SetFillEnds(FeatureOn("widescreen"));
}

const char *FighterKey(int number) {
    return ChosenKey(number);
}

void SteerSelect(Machine &m) {
    static constexpr const char *kLast[2] = {"solo_last_me", "solo_last_them"};
    const bool off = g_solo.portraitDrawn != nullptr; // (the portraits are taken by the game's own cursor)
    static const bool film = getenv("SOLO_STEER") != nullptr; // (filming, with --movie: our cursor also when the menus were not what started the game)
    const bool here = !off && g_solo.selectScreen && (film || (g_solo.playing && g_solo.playing())) && Ram8(sfiii3::kMatchState) == 0;
    for (int p = 0; p < 2; p++) {
        Steer &s = g_steer[p];
        const int state = here ? Ram8(sfiii3::kSelectState[p]) : 0;
        int at = 0; // (the place the game's cursor is on)
        const char *key = FaceKey(Ram8(kSelectRow[p]), Ram8(kSelectColumn[p]));
        for (int i = 0; i < kSoloRows * kSoloColumns; i++) {
            at = *key && !strcmp(kSoloGrid[i / kSoloColumns][i % kSoloColumns], key) ? i : at;
        }
        if (state >= 2 && state <= 4) { // (a kick goes back: Port::SoloBack; it chooses nothing)
            m.players[p] &= static_cast<uint16_t>(~(kKick1 | kKick2 | kKick3));
        }
        if (state != 2) {
            if (s.began && state >= 3) {
                SetFeatureValue(kLast[p], at + 1);
            }
            s = {};
            continue;
        }
        constexpr uint16_t kStick = 15, kPunches = 0x3F0; // (system.h: the ways, then the six buttons)
        uint16_t &held = m.players[p];
        const uint16_t ways = held & kStick, buttons = held & kPunches;
        held &= static_cast<uint16_t>(~kStick);
        const auto go = [&](int place) {
            for (int row = 0; row < 7; row++) {
                for (int column = 0; column < 3; column++) {
                    if (const char *one = FaceKey(row, column); *one && !strcmp(one, kSoloGrid[place / kSoloColumns][place % kSoloColumns])) {
                        const bool right = column > 0 && *FaceKey(row, column - 1);
                        SetRam8(kSelectRow[p], static_cast<uint8_t>(row));
                        SetRam8(kSelectColumn[p], static_cast<uint8_t>(right ? column - 1 : column + 1));
                        held = static_cast<uint16_t>((held & ~kPunches) | (right ? 1 : 2));
                        s.wait = 3; // (let go again before the next)
                        s.to = place;
                        return;
                    }
                }
            }
        };
        if (!s.began) { // (it begins on the one taken last)
            s.began = true;
            const int last = FeatureValue(kLast[p]);
            go(last >= 1 && last < kSoloRows * kSoloColumns ? last - 1 : p);
            continue;
        }
        if (s.picked && s.to == at) { // (random was chosen: to someone, then the button)
            s.picked++;
            s.wait = 0;
            held = static_cast<uint16_t>((held & ~kPunches) | (s.picked > 6 && s.picked < 12 ? s.button : 0));
            if (s.picked > 40) { // (not taken: asked again)
                s.picked = 0;
            }
            continue;
        }
        if (s.wait) {
            s.wait--;
            held &= static_cast<uint16_t>(~kPunches);
            continue;
        }
        if (s.to >= 0 && s.to != at) {
            go(s.to);
            continue;
        }
        s.to = -1;
        if (s.random && buttons) {
            static uint32_t dice = static_cast<uint32_t>(std::time(nullptr));
            dice = dice * 1664525u + 1013904223u + m.players[0];
            s.button = buttons, s.picked = 1, s.random = false;
            go(static_cast<int>((dice >> 9) % (kSoloRows * kSoloColumns - 1)));
            continue;
        }
        const bool fire = ways && (s.hold == 0 || (s.hold >= 16 && (s.hold - 16) % 7 == 0));
        s.hold = ways ? s.hold + 1 : 0;
        if (fire) {
            const int from = s.random ? kSoloRows * kSoloColumns - 1 : at;
            const int column = (from % kSoloColumns + (ways & 1 ? 1 : 0) - (ways & 2 ? 1 : 0) + kSoloColumns) % kSoloColumns;
            const int row = (from / kSoloColumns + (ways & 4 ? 1 : 0) - (ways & 8 ? 1 : 0) + kSoloRows) % kSoloRows;
            const int to = row * kSoloColumns + column;
            s.random = to == kSoloRows * kSoloColumns - 1;
            if (!s.random && (to != at || from != at)) {
                go(to);
            }
        }
    }
}

} // namespace cps3recomp
