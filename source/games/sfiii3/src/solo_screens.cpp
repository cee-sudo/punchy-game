// SPDX-License-Identifier: GPL-3.0-only
// solo: character select, super art select, the next opponent and versus made to fill the widescreen picture. The game draws
// them for the board's 384 columns; here the frame's finished list of tiles is changed before it is drawn (raster.h,
// g_frameMade), for the CPU and the graphics card alike. The game's memory is not touched.
//
// Priorities, colour rows and places below: measured 2026-12-25 from the tile lists of those screens.
#include "taps.h"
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
bool TourChooses(); // (solo_tour.cpp)
int SongNow(); // music.cpp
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
// The game goes on as ever under it; what is seen is all ours (port/solo_menu.cpp). The versus and the winner's screens are the game's own.
// Places and priorities: measured 2026-12-25
constexpr int kPortraitFrom = 75, kPortraitTo = 77, kClockWord = 70, kClockWordTwo = 69, kBackdropTwo = 76, kSelectBanner = 73;
constexpr uint32_t kSelectRow[2] = {0x020154CF, 0x020154D1}, kSelectColumn[2] = {0x0201566B, 0x0201566D}; // (Grouflon's 3rd_training_lua)
constexpr int kFacesIn = 8;           // (the band's middle is so far left of the faces' own: measured on both selects, 2026-12-25)
constexpr int kFaceLeft = 259;       // the faces' leftmost tile, one player, in the wide picture
constexpr int kColumnX = 41, kColumnY = -9, kRowX = 12, kRowY = -25; // from a face to the next column's, the next row's up
SoloSelect g_view;
int g_pageAt = 0, g_pickedAt = -1, g_doneAt = -1, g_backAt = -1000; // (the frames: whose choice it is begun, their fighter taken, their super art, given back)
void Heard(int sound) { // (port/solo_ui.h, Sound: 0 moved, 2 chosen, 4 all chosen)
    if (g_solo.playing && g_solo.playing()) {
        g_solo.said |= 1u << sound;
    }
}
std::vector<Tile> g_faces, g_portraits;
int g_frames = 0, g_path = -1000, g_seen = -100, g_began = 0, g_arts = -1, g_changed[2] = {}, g_facesBy = 0, g_tookAt = -1, g_closedAt = -1000; // (g_closedAt: the bubble closed again by Back)

const char *FaceKey(int row, int column) { // (rows from the lowest; each checked against the game's own name for it)
    static constexpr const char *kBoard[7][3] = {{"", "yang", "ken"}, {"alex", "twelve", "hugo"}, {"sean", "makoto", "elena"}, {"ibuki", "chunli", "dudley"}, {"necro", "q", "oro"}, {"urien", "remy", "ryu"}, {"gouki", "yun", ""}};
    return row < 7 && column < 3 ? kBoard[row][column] : "";
}
// Our own cursor. The game's faces are on a board of 7 rows of 3 that leans; ours stand otherwise, are gone to at the menus' speed
// and with random and the hidden two (kSoloGrid), so at character select the stick is kept from the game, and to go to a fighter its cursor is put beside them and moved there by one press:
// it does the rest as ever (the sound, the fighter loaded). Never in a fight: only while a cursor is choosing
struct Steer {
    Steps steps{16};                    // (the stick: 16 ms a frame)
    unsigned want = 0;                  // (its step, waiting while the cursor is on its way)
    int wait = 0, picked = 0;           // (frames left alone, frames since random was chosen)
    uint16_t button = 0;                // (what chose it)
    int to = -1;                        // (the place it is on its way to: sent again until it is there, the game not always listening)
    int special = -1;                   // (the place of ours the cursor is on that the game's board has not: Gill, Shin Akuma, random)
    uint16_t late = 0, was = 0;         // (punches tapped while the cursor was on its way: given once it is there; those held the frame before)
    int lateFor = 0;
    int taken = 0;                      // (frames since the button took the fighter: the game goes on only 25 frames later [measured 2026-12-30], our page at once)
    bool began = false, starts = false; // (starts: Start held)
} g_steer[2];
// The super arts, the same way: the game's own cursor goes round them slowly and hears nothing meanwhile. Ours is put where the stick
// says at once, by the game's own number of it; the punch that takes it is the game's as ever
struct SteerArt {
    Steps steps{16}, across{16};
    int colour = -1, colourWas = 0, colourWay = 1, colourAt = -1000; // (left and right: the set of colours, the one before, which way it went and when)
    unsigned wantColour = 0;
    bool colouring = false;      // (the fighter's bubble is open: the colour first, then the super art)
    int at = -1;                 // (the one gone to; -1: where the game has it)
    unsigned want = 0;           // (a press that waits until the step before it has come in)
    uint16_t late = 0, was = 0;  // (punches tapped as the arts come in: given once they are there)
    int lateFor = 0;
    bool on = false;
} g_steerArt[2];
int g_secret[2] = {-1, -1}; // (chosen: Gill or Shin Akuma, by the game's number)
int SecretPlace(int p) { // (its place in our grid)
    return g_secret[p] ? kSoloShin : kSoloGill;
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
    std::vector<uint32_t> out(512 * 288, 0x01FF00FF); // (nothing there: black is a colour of theirs, Oro's hair is full of it)
    for (const Tile &t : g_portraits) {
        if (!t.producer) {
            native::DrawTile(t, textures, colours, out.data(), 512, 288, 64, 32, 256, 0);
        }
    }
    for (uint32_t &c : out) {
        c = c == 0x01FF00FF ? 0 : c | 0xFF000000u;
    }
    g_solo.portraitDrawn(g_view.side[0].key, out, false);
}
void SelectUnder(uint32_t *, int, int, const uint16_t *colours, const uint8_t *textures) {
    KeepPortrait(colours, textures);
}
void SelectOver(uint32_t *pixels, int width, int height, const uint16_t *, const uint8_t *) {
    g_solo.selectScreen(g_view, pixels, width, height);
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
    if (!g_solo.selectScreen) {
        return false;
    }
    const auto state = [](int p) { const int s = Ram8(sfiii3::kSelectState[p]); return s == 2 && g_steer[p].taken ? 3 : s; }; // (taken: ours is a page further already)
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
    if (static const bool told = getenv("SOLO_SCREENS_LOG") != nullptr; told && g_frames % std::max(1, atoi(getenv("SOLO_SCREENS_LOG"))) == 0) { // (the checks: what the screen is made of)
        std::map<int, int> had;
        for (size_t i = 0; i < f.tiles.size(); i++) {
            had[f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : 84] += f.tiles[i].sx < f.tiles[i].ex;
        }
        fprintf(stderr, "screen %d: match %d step %d, choosing %d %d, rival %d.%d of %d %d at %d %02x:", g_frames, g_state, g_step, state(0), state(1), Ram8(0x02016CF4), Ram8(0x02016CF5), Ram8(0x02016CF8), Ram8(0x02016CF9), Ram8(0x02016CFE), Ram8(0x02016CFC));
        for (const auto &[priority, count] : had) {
            fprintf(stderr, " %d", count ? priority : -priority);
        }
        fprintf(stderr, "\n");
    }
    // (the versus screen only on the way from select or the next opponent: the winner's screen has the same two portraits)
    if (choosing || next) {
        g_path = g_frames;
    }
    const bool versus = !choosing && !clock && first && second && g_frames - g_path < 60;
    const bool leaving = clock && g_frames - g_path < 60 && (banner || state(1) == 5) && (state(0) == 5 || state(1) == 5);
    if (!choosing && !leaving && !versus) {
        return false;
    }
    g_path = g_frames;
    if (g_frames - g_seen > 20) {
        g_began = g_frames;
        g_view = {};
        g_arts = -1;
        g_pageAt = g_frames, g_pickedAt = g_doneAt = g_tookAt = -1, g_backAt = -1000;
        if (state(0) == 3 || state(0) == 4) { // (come back from the first opponent: the fighter is long chosen)
            g_pageAt = g_frames - 100, g_pickedAt = g_frames - 30;
        }
    }
    if (FastForward()) { // (on the way there, unseen: sparring and practice are 80 frames into it before anyone sees it [measured]; the page comes in when it is seen)
        g_began = g_pageAt = g_frames;
    }
    g_seen = g_frames;
    g_view.age = g_frames - g_began, g_view.frame = g_frames;
    g_view.two = state(1) >= 1 || versus;
    if (versus != g_view.versus) {
        g_changed[0] = g_changed[1] = g_frames;
    }
    g_view.versus = versus;
    bool arts = false;
    for (int p = 0; p < 2; p++) {
        auto &side = g_view.side[p];
        const int row = Ram8(kSelectRow[p]), column = Ram8(kSelectColumn[p]), art = std::min<int>(Ram8(versus ? sfiii3::kArt[p] : sfiii3::kSelectArt[p]), 2);
        const char *key = versus ? g_secret[p] == 15 ? "shin" : ChosenKey(Ram8(sfiii3::kChosen[p])) : g_steer[p].special >= 0 ? kSoloGrid[g_steer[p].special / kSoloColumns][g_steer[p].special % kSoloColumns] :
                          state(p) >= 3 && g_secret[p] >= 0 ? kSoloGrid[SecretPlace(p) / kSoloColumns][SecretPlace(p) % kSoloColumns] : FaceKey(row, column);
        const int now = versus ? 5 : state(p);
        if (key != side.key || art != side.art) { // (not as they are taken or given back: they stand there already)
            g_changed[p] = g_frames;
        }
        side.colour = std::max(g_steerArt[p].colour, 0), side.colourWas = g_steerArt[p].colourWas, side.colourWay = g_steerArt[p].colourWay, side.colourSince = g_frames - g_steerArt[p].colourAt;
        side.random = now == 2 && g_steer[p].special == kSoloRandom;
        side.state = now, side.key = key, side.art = art, side.since = g_frames - g_changed[p];
        arts |= side.state == 3 || side.state == 4;
        // (its face: from the lowest row's leftmost, one row up being kFaceLeft)
        side.faceX = column * kColumnX + (row - 1) * kRowX + 21;
        side.faceY = (g_view.two ? 154 : 138) + column * kColumnY + (row - 1) * kRowY + 14;
    }
    // (whose page: the other side's once the player's super art has blinked, 24 frames)
    const int turn = g_view.two && state(0) >= 5 && (g_view.turn == 1 || (g_doneAt >= 0 && g_frames - g_doneAt >= 24)) ? 1 : 0, mine = state(turn);
    if (turn != g_view.turn) {
        g_view.turn = turn, g_pageAt = g_frames, g_pickedAt = g_doneAt = g_tookAt = -1, g_backAt = -1000;
    }
    static int waited = 0; // (the frames before SteerSelect has said whether there is a colour to choose)
    waited = mine >= 3 && g_steerArt[turn].colour < 0 ? waited + 1 : 0;
    const bool colouring = mine >= 3 && mine < 5 && g_steerArt[turn].colouring, asked = waited > 0 && waited < 4;
    if (colouring && g_tookAt < 0) {
        g_tookAt = g_frames;
        if (g_pickedAt < 0) { // (not when it is come back to)
            Heard(2);
        }
    } else if (!colouring) {
        g_closedAt = g_tookAt >= 0 && mine < 3 ? g_frames : g_closedAt;
        g_tookAt = -1;
    }
    if (mine >= 3 && !colouring && !asked && g_pickedAt < 0) {
        g_pickedAt = g_frames;
        Heard(2);
    } else if ((mine < 3 || colouring) && g_pickedAt >= 0) {
        g_pickedAt = -1, g_backAt = g_frames;
    }
    if (mine >= 5 && g_doneAt < 0) {
        g_doneAt = g_frames;
        Heard(4);
    } else if (mine < 5) {
        g_doneAt = -1;
    }
    g_view.page = g_frames - g_pageAt, g_view.back = g_frames - g_backAt;
    g_view.took = g_tookAt < 0 ? -1 : g_frames - g_tookAt;
    g_view.picked = g_pickedAt < 0 ? -1 : g_frames - g_pickedAt, g_view.done = g_doneAt < 0 ? -1 : g_frames - g_doneAt;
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
    g_faces.clear();
    g_portraits.clear();
    for (size_t i = 0; i < f.tiles.size(); i++) {
        Tile &t = f.tiles[i];
        const int priority = f.tileFrom[i] == Frame::kFromObject ? f.tilePriority[i] : -1;
        if (priority >= kPortraitFrom && priority <= kPortraitTo && !(g_view.two && priority == kBackdropTwo)) {
            if (t.sx < t.ex) { // (with two: 77 the first one's, 75 the second's, and 76 a piece of the game's backdrop between)
                g_portraits.push_back(t);
                g_portraits.back().producer = priority == kPortraitFrom;
            }
        } else {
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

// ---- The next opponent (FIRST STAGE, NEXT STAGE) as the Solo Edition has it ----
// Where the game keeps it (measured 2026-12-28 from its memory, frame by frame: docs/knowledge/GAME.md): its step (1 coming in,
// 2 choosing, 3 on to the versus; 7 to 9 a bonus stage; 4 as 3 with one opponent), the upper and the lower opponent, the one its cursor is on (1, 2), and 0x81 once one is taken
constexpr uint32_t kRivalStep = 0x02016CF4, kRivals = 0x02016CF8, kRivalCursor = 0x02016CFE, kRivalTaken = 0x02016CFC;
SoloRivals g_rivals;
int g_rivalsAt = 0, g_rivalsSeen = -100, g_rivalMoved = -1000, g_rivalPicked = -1;
bool RivalsOn() {
    return g_rivalsSeen >= 0 && g_frames - g_rivalsSeen <= 3;
}
void RivalsOver(uint32_t *pixels, int width, int height, const uint16_t *, const uint8_t *) {
    g_solo.rivalsScreen(g_rivals, pixels, width, height);
}
bool Rivals(Frame &f) {
    const int step = Ram8(kRivalStep);
    if (!g_solo.rivalsScreen || !(g_solo.playing && g_solo.playing()) || !((step >= 1 && step <= 4) || step == 7 || step == 8)) {
        return false;
    }
    bool shade = false; // (the game's own page is there: its dark over everything behind)
    for (size_t i = 0; i < f.tiles.size() && !shade; i++) {
        shade = f.tileFrom[i] == Frame::kFromObject && f.tilePriority[i] == kShade && f.tiles[i].sx < f.tiles[i].ex;
    }
    if (!shade || ((step == 3 || step == 4) && !RivalsOn())) { // (step 3 stays from the one before while the winner's screen shows)
        return false;
    }
    if (!RivalsOn()) {
        g_rivals = {};
        g_rivalsAt = g_frames, g_rivalMoved = -1000, g_rivalPicked = -1;
        g_rivals.kind = step >= 7 ? 2 : g_state == 0 ? 0 : 1;
        g_rivals.me = g_secret[0] == 15 ? "shin" : ChosenKey(Ram8(sfiii3::kChosen[0]));
        g_rivals.at = std::clamp<int>(Ram8(kRivalCursor), 1, 2) - 1;
    }
    g_rivalsSeen = g_path = g_frames;
    for (int i = 0; i < 2 && g_rivals.kind != 2; i++) {
        g_rivals.key[i] = ChosenKey(Ram8(kRivals + i));
    }
    g_rivals.one = g_rivals.kind != 2 && Ram8(kRivals) == Ram8(kRivals + 1); // (the run's last two: the same one twice, 0x01 and not 0x81 when it goes on)
    g_rivals.kind = g_rivals.one && Ram8(kRivals) == 0 ? 3 : g_rivals.kind;
    g_rivals.frame = g_frames;
    g_rivals.page = g_frames - g_rivalsAt, g_rivals.since = g_frames - g_rivalMoved;
    if (g_rivalPicked < 0 && step <= 3 && Ram8(kRivalTaken) == 0x81) { // (taken without us)
        g_rivalPicked = g_frames;
    }
    g_rivals.picked = g_rivalPicked < 0 ? -1 : g_frames - g_rivalPicked;
    for (Tile &t : f.tiles) {
        t.ex = t.sx = 0;
    }
    native::g_pictures.under = [](uint32_t *, int, int, const uint16_t *, const uint8_t *) {}; // (without one the picture is not drawn where ours can be put on it)
    native::g_pictures.over = RivalsOver;
    return true;
}
// ---- After a fight (docs/knowledge/GAME.md, "The winner's screen"; measured 2026-12-28) ----
SoloWinner g_winner;
int g_winnerAt = 0, g_winnerSeen = -100;
void WinnerOver(uint32_t *pixels, int width, int height, const uint16_t *, const uint8_t *) {
    g_solo.winnerScreen(g_winner, pixels, width, height);
}
bool Winner(Frame &f) {
    static const bool old = getenv("SOLO_OLD_WINNER") != nullptr; // (the checks: the game's own)
    const int run = Ram16(kGameStep);
    const bool here = g_step == 1 || (run == kAsksContinue && g_frames - g_winnerSeen <= 3) || (g_frames - g_winnerSeen <= 3 && g_frames - g_winnerAt < 600 && run != kAsksContinue && g_step == 2);
    // (making the portraits, SOLO_KEEP_WINNER=FILE: the winner's own picture, 512 x 288 of 32 bits; Gill's is seen nowhere else: assets/solo/ui/gill.py)
    if (static const char *const keep = getenv("SOLO_KEEP_WINNER"); keep && here) {
        static const int priority = atoi(getenv("SOLO_KEEP_PRIORITY"));
        g_portraits.clear();
        for (size_t i = 0; i < f.tiles.size(); i++) {
            if (f.tileFrom[i] == Frame::kFromObject && f.tilePriority[i] == priority && f.tiles[i].sx < f.tiles[i].ex) {
                g_portraits.push_back(f.tiles[i]);
            }
        }
        native::g_pictures.over = [](uint32_t *, int, int, const uint16_t *colours, const uint8_t *textures) {
            std::vector<uint32_t> out(512 * 288, 0);
            for (const Tile &t : g_portraits) {
                native::DrawTile(t, textures, colours, out.data(), 512, 288, 0, 32, 256, 0);
            }
            if (FILE *file = g_portraits.size() > 20 ? fopen(keep, "wb") : nullptr) {
                fwrite(out.data(), 4, out.size(), file);
                fclose(file);
            }
        };
        native::g_pictures.under = [](uint32_t *, int, int, const uint16_t *, const uint8_t *) {};
        return true;
    }
    if (old || !g_solo.winnerScreen || !(g_solo.playing && g_solo.playing()) || !here) {
        return false;
    }
    if (g_frames - g_winnerSeen > 3) {
        bool drawn = false; // (the black after the fight lifts as their picture is there: priority 72, measured 2026-12-28)
        for (size_t i = 0; i < f.tiles.size() && !drawn; i++) {
            drawn = f.tileFrom[i] == Frame::kFromObject && f.tilePriority[i] == 72 && f.tiles[i].sx < f.tiles[i].ex;
        }
        if (!drawn) {
            return false;
        }
        g_winner = {};
        g_winnerAt = g_frames;
        const int won = Ram8(sfiii3::kRoundsWon[0]), lost = Ram8(sfiii3::kRoundsWon[1]), who = won >= lost ? 0 : 1;
        g_winner.mine = !who;
        g_winner.key = g_secret[who] == 15 ? "shin" : ChosenKey(Ram8(sfiii3::kChosen[who]));
        g_winner.loser = g_secret[!who] == 15 ? "shin" : ChosenKey(Ram8(sfiii3::kChosen[!who]));
    }
    g_winnerSeen = g_frames; // (g_path not: character select would be taken for on again)
    g_winner.page = g_frames - g_winnerAt, g_winner.frame = g_frames;
    if (g_winner.mine && !(g_solo.sparringOn && g_solo.sparringOn())) {
        static constexpr uint32_t kMarks[4] = {0x02010C4C, 0x02010C4E, 0x02010C50, 0x02010C52}, kGrade = 0x02010C90, kScore = 0x0201139C;
        for (int i = 0; i < 4; i++) {
            g_winner.marks[i] = Ram16(kMarks[i]);
        }
        g_winner.grade = Ram16(kGrade);
        g_winner.score = Ram16(kScore) << 16 | Ram16(kScore + 2);
    }
    // What they say: how many letters, then for each its place across, its line (0, or 0xFFF0) and its picture's number
    // (0x02041DCC after a win, 0x020325CC after a loss, perhaps elsewhere too: found by how it looks)
    static uint32_t kSaid = 0x02041DCC;
    const auto said = [](uint32_t at) {
        const int n = Ram16(at);
        bool good = n > 4 && n < 100;
        for (int i = 0; i < n && good; i++) {
            const uint32_t one = at + 2 + static_cast<uint32_t>(i) * 8;
            const int line = Ram16(one + 2), code = Ram16(one + 6);
            good = (line == 0 || line == 0xFFF0) && Ram16(one + 4) == 0 && code >= 0xB500 && code < 0xB700;
        }
        return good;
    };
    bool there = said(kSaid);
    for (uint32_t at = 0x02028000; !there && g_winner.words[0].empty() && at < 0x02058000; at += 2) {
        if (said(at)) {
            kSaid = at, there = true;
        }
    }
    if (const int n = there ? Ram16(kSaid) : 0; n > 0) {
        std::array<std::vector<std::pair<int, char>>, 2> lines;
        for (int i = 0; i < n; i++) {
            const uint32_t at = kSaid + 2 + static_cast<uint32_t>(i) * 8;
            const int code = Ram16(at + 6), line = Ram16(at + 2) ? 1 : 0;
            const char c = code >= 0xB5A8 && code <= 0xB5C1 ? static_cast<char>('a' + code - 0xB5A8) : code >= 0xB5C8 && code <= 0xB5E1 ? static_cast<char>('A' + code - 0xB5C8) :
                           code >= 0xB577 && code <= 0xB580 ? static_cast<char>('0' + code - 0xB577) : code == 0xB5C2 ? '!' : code == 0xB5C3 ? '?' : code == 0xB5C4 ? '.' : code == 0xB5C5 ? ',' : code == 0xB5C7 ? '\'' : 0;
            if (!c && getenv("SOLO_TOLD")) {
                fprintf(stderr, "winner: letter %04X not known\n", code);
            }
            lines[static_cast<size_t>(line)].push_back({static_cast<int16_t>(Ram16(at)), c ? c : ' '});
        }
        for (size_t l = 0; l < 2; l++) {
            std::string &out = g_winner.words[l];
            out.clear();
            for (size_t i = 0; i < lines[l].size(); i++) {
                const int gap = i ? (lines[l][i].first - lines[l][i - 1].first) & 0xFF : 8;
                out += gap > 12 ? " " : "";
                out += lines[l][i].second;
            }
        }
    }
    for (Tile &t : f.tiles) {
        t.ex = t.sx = 0;
    }
    native::g_pictures.under = [](uint32_t *, int, int, const uint16_t *, const uint8_t *) {};
    native::g_pictures.over = WinnerOver;
    return true;
}
// The stick and the buttons there: ours. Its cursor is put where ours is, and the punch that takes the opponent is given once it
// listens (a later stage's page listens only some 170 frames after it comes)
void SteerRivals(Machine &m) {
    static uint16_t was = 0;
    static int given = 0;
    if (!RivalsOn() || g_rivals.kind == 2) {
        was = 0xFFFF, given = 0;
        return;
    }
    uint16_t &held = m.players[0];
    const uint16_t pressed = held & ~was;
    was = held;
    held &= static_cast<uint16_t>(~(0x3FF | kStart));
    if (g_rivals.one) {
        return;
    }
    if (g_rivals.page >= 44 && g_rivalPicked < 0) { // (nothing faster than it moves: the user)
        if ((pressed & (kUp | kDown)) && g_rivals.since >= 6) {
            const int to = pressed & kDown ? 1 : 0;
            if (to != g_rivals.at) {
                g_rivals.at = to, g_rivalMoved = g_frames;
                Heard(0);
            }
        } else if (pressed & (kPunch1 | kPunch2 | kPunch3 | kStart)) {
            g_rivalPicked = g_frames;
            Heard(4);
        }
    }
    if (Ram8(kRivalStep) == 2 && Ram8(kRivalTaken) != 0x81) {
        SetRam8(kRivalCursor, static_cast<uint8_t>(g_rivals.at + 1));
        if (g_rivalPicked >= 0) { // (pressed and let go until it is heard)
            held |= ++given % 8 < 4 ? kPunch1 : 0;
        }
    }
}

bool MakeGill(Frame &f);
// The first player's fighter alone, its palettes 08-0F (model.cpp), in the numbers of its colours
void TakeStanding(const Frame &f, const uint8_t *textures) {
    static const std::vector<uint16_t> numbers = [] {
        std::vector<uint16_t> all(native::Palette::kColours, 0);
        for (uint16_t i = 0; i < 0x400; i++) {
            all[i] = i;
        }
        return all;
    }();
    static std::vector<uint32_t> drawn;
    drawn.assign(512 * 288, 0);
    const auto &objects = TheMachine()->board.native.objects;
    for (size_t i = 0; i < f.tiles.size(); i++) {
        if (f.tileFrom[i] == Frame::kFromObject && f.tiles[i].mode == 0 && f.tiles[i].sx < f.tiles[i].ex && f.tileObject[i] < objects.size()) {
            if (const uint32_t palette = objects[f.tileObject[i]].words[0] & 0x1FF; palette >= 8 && palette < 16) {
                native::DrawTile(f.tiles[i], textures, numbers.data(), drawn.data(), 512, 288, 0, 32, 256, 0);
            }
        }
    }
    // (they always stand in the middle, wherever the camera has gone: the picture is the same again whenever they are)
    const auto &camera = TheMachine()->board.native.camera;
    const int across = static_cast<int16_t>(Ram16(sfiii3::kPlayer[0] + sfiii3::kX)) - camera.x, down = camera.y;
    g_solo.stands.assign(drawn.size(), 0);
    for (int y = 0; y < 288; y++) {
        for (int x = 0; x < 512; x++) {
            const uint32_t c = drawn[static_cast<size_t>(y) * 512 + static_cast<size_t>(x)];
            const int tx = x - across, ty = y - down;
            if ((c & 0xFFFFFF) && tx >= 0 && tx < 512 && ty >= 0 && ty < 288) {
                g_solo.stands[static_cast<size_t>(ty) * 512 + static_cast<size_t>(tx)] = static_cast<uint16_t>((c >> 3 & 31) | (c >> 11 & 31) << 5 | (c >> 19 & 31) << 10);
            }
        }
    }
}
void FrameMade(Frame &f, int margin, const uint8_t *textures) {
    native::g_pictures.under = native::g_pictures.over = nullptr;
    if (g_solo.makingFighter >= 0 && g_state >= 1) {
        TakeStanding(f, textures);
        g_solo.entering = g_state == 1 && g_step == 3;
    }
    if (g_solo.makingGill) {
        MakeGill(f);
        return;
    }
    if (margin < 0 || f.tilePriority.size() != f.tiles.size() || f.tileFrom.size() != f.tiles.size()) {
        return;
    }
    if (static const bool told = getenv("SOLO_TIMES") != nullptr; told) {
        fprintf(stderr, "made %d: state %d step %d, seen %d, tiles %d, cursor %d %s\n", g_frames, g_state, g_step, g_frames - g_seen, static_cast<int>(f.tiles.size()), g_view.side[0].since, g_view.side[0].key);
    }
    if (g_state == 7) { // (a round's points, VITAL TIME COMPLETE: the long line over them left out, the user, 2026-12-31: "just get rid of that top line". Its own row, priority 7 at line 40, measured then)
        static const bool asWas = getenv("SOLO_LONG_LINE") != nullptr; // (the checks)
        for (size_t i = 0; !asWas && i < f.tiles.size(); i++) {
            if (f.tileFrom[i] == Frame::kFromObject && f.tiles[i].base == 0x7BC0 &&
                (g_solo.talkAfter ? f.tilePriority[i] >= 5 && f.tilePriority[i] <= 7 : f.tilePriority[i] == 7 && f.tiles[i].sy == 40)) { // (World Tour: no points at all)
                f.tiles[i].ex = f.tiles[i].sx = 0;
            }
        }
    }
    if (g_state != 0 && margin) {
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
    if (Rivals(f) || Select(f) || Winner(f)) {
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
    if (!margin) { // (a 4:3 picture, OG: ours are there too, and nothing of the game's own needs to be made wider)
        return;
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
// ---- Gill's pictures (port/solo_parts.cpp): character select has none of him. His face is on the life bar, his portrait on the page after a fight he
// won (priority 72, measured 2026-12-28): so the first player is made him before the match, and wins it by the clock
int g_gillFight = 0, g_gillPage = 0;
void GillWins() {
    if (g_state == 0 && Ram8(sfiii3::kLocked[0]) != 0xFF) {
        SetRam8(sfiii3::kChosen[0], 0);
        g_gillFight = g_gillPage = 0;
    }
    if (g_state == 2 && Ram8(sfiii3::kLocked[0]) == 0xFF) {
        SetRam8(sfiii3::kPlayer[0] + sfiii3::kLife, 160);
        SetRam8(sfiii3::kPlayer[1] + sfiii3::kLife, 40);
        if (++g_gillFight > 100) {
            SetRam8(sfiii3::kClock, std::min<int>(Ram8(sfiii3::kClock), 1));
        }
    }
}
bool MakeGill(Frame &f) {
    g_solo.gillOnBar = g_gillFight == 90;
    const bool page = g_state != 2 && g_gillFight > 100 && g_step >= 1;
    if (!g_solo.portraitDrawn || !page) {
        return false;
    }
    g_portraits.clear();
    for (size_t i = 0; i < f.tiles.size(); i++) {
        const Tile &t = f.tiles[i];
        if (f.tileFrom[i] == Frame::kFromObject && t.sx < t.ex && f.tilePriority[i] == 72) {
            g_portraits.push_back(t);
        }
    }
    if (g_portraits.size() <= 20 || ++g_gillPage < 90) { // (it has come in by then)
        return false;
    }
    native::g_pictures.under = [](uint32_t *, int, int, const uint16_t *, const uint8_t *) {};
    native::g_pictures.over = [](uint32_t *, int, int, const uint16_t *colours, const uint8_t *textures) {
        std::vector<uint32_t> out(512 * 288, 0);
        for (const Tile &t : g_portraits) {
            native::DrawTile(t, textures, colours, out.data(), 512, 288, 0, 32, 256, 0);
        }
        g_solo.portraitDrawn("gill", out, false);
        g_solo.makingGill = false;
    };
    return true;
}
} // namespace

bool WideNow(); // widescreen.cpp

void SoloScreensBeforeFrame() {
    g_state = Ram8(sfiii3::kMatchState);
    g_step = Ram8(kMatchStep);
    g_frames++;
    if (g_solo.makingGill) {
        GillWins();
    }
    if (g_solo.makingFighter >= 0 && g_state == 0 && Ram8(sfiii3::kLocked[0]) != 0xFF) {
        SetRam8(sfiii3::kChosen[0], static_cast<uint8_t>(g_solo.makingFighter));
        SetRam8(sfiii3::kSelectColour[0], 0);
    }
    // (the checks, SOLO_WIN: every round won by the clock, to come to the next opponent; SOLO_LOSE: lost)
    if (static const bool win = getenv("SOLO_WIN") || getenv("SOLO_LOSE"), lose = getenv("SOLO_LOSE"); win && g_state == 2 && Ram8(sfiii3::kLocked[0]) == 0xFF) {
        SetRam8(sfiii3::kPlayer[lose] + sfiii3::kLife, 160);
        SetRam8(sfiii3::kPlayer[!lose] + sfiii3::kLife, 40);
        SetRam8(sfiii3::kClock, std::min<int>(Ram8(sfiii3::kClock), 1));
    }
    // (the checks, SOLO_GRADE=N: the fight judged so)
    if (static const char *const grade = getenv("SOLO_GRADE"); grade && g_state == kMatchOver) {
        SetRam8(0x02010C90, 0), SetRam8(0x02010C91, static_cast<uint8_t>(atoi(grade)));
    }
    // (the checks, SOLO_RAM=EVERY:FOLDER/PREFIX: the game's memory, to look for where something is kept)
    if (static const char *const dump = getenv("SOLO_RAM"); dump) {
        static const int every = atoi(dump);
        static const char *const when = getenv("SOLO_RAM_WHEN"); // (FROM-TO: only those of the program's frames)
        static const long from = when ? atol(when) : 0, to = when && strchr(when, '-') ? atol(strchr(when, '-') + 1) : 1L << 30;
        const long now = TheMachine() ? static_cast<long>(TheMachine()->frame) : 0;
        if (every > 0 && now % every == 0 && now >= from && now <= to) {
            if (FILE *out = fopen((std::string(strchr(dump, ':') + 1) + std::to_string(now)).c_str(), "wb")) {
                for (uint32_t at = 0x02000000; at < 0x02080000; at++) {
                    fputc(Ram8(at), out);
                }
                fclose(out);
            }
        }
    }
    native::g_pictures.whole = g_solo.makingGill || g_solo.selectScreen && FeatureOn("wide_hud") && (g_state == 0 || (g_state == kMatchOver && g_step != 0));
    static const bool checked = getenv("SOLO_HOLD_CLOCK") != nullptr; // (sf3.py hashcheck: that it changes no fight)
    if (native::g_pictures.whole && (checked || (g_solo.playing && g_solo.playing()))) {
        HoldClock();
    }
    native::g_frameMade = FrameMade;
    // A stage's layers whose art ends short of the wider picture at the stage's ends: their own end again, not black
    native::SetFillEnds(WideNow());
}

// Nothing of the game's own is heard at character select, neither its music (song 2) nor its voices (the user, 2026-12-28): only the menus' sounds
bool SelectSilent() {
    return (g_solo.playing && g_solo.playing()) && (SongNow() == 2 || (g_view.age > 0 && !g_view.versus && g_frames - g_seen <= 3) || RivalsOn());
}

bool ChoosingRival() {
    return RivalsOn() && g_rivals.kind == 0 && !g_rivals.one && g_rivalPicked < 0;
}

const char *FighterKey(int number) {
    return ChosenKey(number);
}

// Whether character select can be on: before a match, and after one lost and gone on from, where the match's state stays at its last with the step
// after it on (there ours was drawn, but the game's own cursor moved, on its own board: "WASD glitches", a player, 2026-12-30)
bool SelectCanBe() {
    const uint8_t state = Ram8(sfiii3::kMatchState);
    return state == 0 || (state >= kMatchOver && Ram8(sfiii3::kMatchState + 2) != 0);
}

int ColourOf(int p) { // (who chose or was chosen, by the game's number)
    if (g_secret[p] < 0 && g_steer[p].taken) { // (not chosen for the game yet: whoever its cursor is on)
        for (int i = 0; i < 21; i++) {
            if (!strcmp(ChosenKey(i), FaceKey(Ram8(kSelectRow[p]), Ram8(kSelectColumn[p])))) {
                return i;
            }
        }
    }
    return g_secret[p] >= 0 ? g_secret[p] : Ram8(sfiii3::kChosen[p]);
}
[[maybe_unused]] const bool g_backReady = [] {
    g_solo.backToColour = [] {
        const int p = g_view.turn, state = g_steer[p].taken ? 3 : Ram8(sfiii3::kSelectState[p]);
        if (g_frames - g_seen > 3 || g_view.versus || (state != 3 && state != 4) || g_steerArt[p].colouring || g_steerArt[p].colour < 0 || SoloColours(ColourOf(p)) < 2) {
            return false;
        }
        g_steerArt[p].colouring = true;
        return true;
    };
    g_solo.untake = [] { // (Back before the game has gone on: the cursor begins again on the one taken)
        const int p = g_view.turn;
        const bool was = g_steer[p].taken != 0;
        if (was) {
            g_steer[p] = {};
        }
        return was;
    };
    return true;
}();
void SteerSelect(Machine &m) {
    if ((g_solo.trialOn && g_solo.trialOn()) || TourChooses()) { // (a trial takes its two fighters itself, unseen)
        return;
    }
    SteerRivals(m);
    static constexpr const char *kLast[2] = {"solo_last_me", "solo_last_them"};
    const bool off = g_solo.portraitDrawn != nullptr; // (the portraits are taken by the game's own cursor)
    static const bool film = getenv("SOLO_STEER") != nullptr; // (filming, with --movie: our cursor also when the menus were not what started the game)
    const bool here = !off && g_solo.selectScreen && (film || (g_solo.playing && g_solo.playing())) && SelectCanBe();
    for (int p = 0; p < 2; p++) {
        Steer &s = g_steer[p];
        const int state = here ? Ram8(sfiii3::kSelectState[p]) : 0;
        int at = 0; // (the place the game's cursor is on)
        const char *key = FaceKey(Ram8(kSelectRow[p]), Ram8(kSelectColumn[p]));
        for (int i = 0; i < kSoloRows * kSoloColumns; i++) {
            const char *one = kSoloGrid[i / kSoloColumns][i % kSoloColumns];
            at = *key && one && !strcmp(one, key) ? i : at;
        }
        const bool taken = state == 2 && s.taken;
        // (nothing is pressed faster than it moves: not while the page, or the super arts, are still coming in, nor before the step before has: the user)
        const bool seen = g_frames - g_seen <= 3, early = seen && (g_view.turn != p || (state == 2 && !taken && (g_view.page < 44 || g_view.back < 14 || g_frames - g_closedAt < 14)) || ((taken || (state >= 3 && state <= 4)) && (g_steerArt[p].colouring ? g_view.took < 14 : g_view.picked < 52)));
        // (a button down as a page comes in is still the press that led there: nothing until it has been let go. Held a little long it opened the colours by itself, or
        // went through them and the super arts too: "its already on the screen to pick colors", the user, 2026-12-30)
        static int pageOf[2] = {};
        static uint16_t stuck[2] = {};
        const int page = state < 2 || state > 4 ? 0 : state == 2 && !taken ? 1 : g_steerArt[p].colouring ? 2 : 3;
        const uint16_t down = m.players[p] & 0x3F0;
        stuck[p] = page != pageOf[p] || early ? down : stuck[p] & down;
        pageOf[p] = page;
        if (page) {
            m.players[p] &= static_cast<uint16_t>(~stuck[p]);
        }
        if (state >= 2 && state <= 4 && early) {
            m.players[p] &= static_cast<uint16_t>(~0x3FF);
        }
        const bool stepping = seen && g_view.side[p].since < 6;
        if (state >= 2 && state <= 4) { // (Start is ours here)
            s.starts = (m.players[p] & kStart) != 0;
            m.players[p] &= static_cast<uint16_t>(~kStart);
        }
        if (state >= 2 && state <= 4) { // (a kick goes back: Port::SoloBack; it chooses nothing)
            m.players[p] &= static_cast<uint16_t>(~(kKick1 | kKick2 | kKick3));
        }
        if (state < 2 && (p == 1 || state == 1)) {
            g_secret[p] = -1;
        }
        // (Gill and Shin Akuma: whoever the game's own cursor chose is made one of them until the match is on, as "Play as Gill" does)
        if (here && state >= 3 && g_secret[p] >= 0 && Ram8(sfiii3::kLocked[0]) != 0xFF && Ram8(sfiii3::kLocked[1]) != 0xFF) {
            SetRam8(sfiii3::kChosen[p], static_cast<uint8_t>(g_secret[p]));
        }
        if (taken || state == 3 || state == 4) {
            SteerArt &a = g_steerArt[p];
            constexpr uint16_t kStick = 15, kPunches = 0x70;
            uint16_t &held = m.players[p];
            if (!a.on) {
                const SteerArt last = a;
                a = {};
                a.colour = last.colour, a.colourWas = last.colourWas, a.colouring = last.colouring; // (come back to: chosen before)
                a.on = true, a.was = held & kPunches;
            }
            const unsigned pressed = a.steps.Step(held & kStick, m.frame), way = a.colouring ? 0 : pressed & (kUp | kDown), aside = a.colouring ? pressed : 0;
            const uint16_t tapped = held & kPunches & ~a.was;
            a.was = held & kPunches;
            held &= static_cast<uint16_t>(~kStick);
            a.want = way ? way : a.want;
            if (const unsigned step = stepping ? 0 : a.want) {
                a.want = 0;
                Heard(0);
                a.at = ((a.at < 0 ? Ram8(sfiii3::kSelectArt[p]) : a.at) + (step & kDown ? 1 : 2)) % 3;
            }
            if (a.at >= 0 && !taken) {
                SetRam8(sfiii3::kSelectArt[p], static_cast<uint8_t>(a.at));
            }
            // The colour: each fighter's last one, until left or right says another. Never the other side's own, where both are the same fighter
            const int who = ColourOf(p), sets = SoloColours(who), taken = p == 1 && ColourOf(0) == who && sets > 1 ? g_steerArt[0].colour : -1;
            const std::string kept = "solo_color_" + std::to_string(who);
            if (a.colour < 0) {
                a.colour = p ? 0 : std::clamp(FeatureValue(kept.c_str()), 0, sets - 1);
                a.colour = a.colour == taken ? (a.colour + 1) % sets : a.colour;
                a.colouring = sets > 1;
            }
            a.wantColour = aside ? aside : a.wantColour;
            if (const unsigned step = g_frames - a.colourAt < 8 ? 0 : a.wantColour) { // (not before the one before it has come over them)
                a.wantColour = 0;
                if (sets > 1) {
                    const int by = step & (kRight | kUp) ? 1 : sets - 1;
                    a.colourWas = a.colour, a.colourWay = step & (kRight | kUp) ? 1 : -1, a.colourAt = g_frames;
                    do {
                        a.colour = (a.colour + by) % sets;
                    } while (a.colour == taken);
                    Heard(0);
                    if (p == 0) {
                        SetFeatureValue(kept.c_str(), a.colour);
                    }
                }
            }
            if (a.colouring) { // (the punch takes the colour: the game hears nothing of it)
                a.colouring = !tapped;
                held &= static_cast<uint16_t>(~kPunches);
            } else if (taken || state == 3) {
                a.late |= tapped;
            } else if (a.late) {
                held |= a.late;
                if (++a.lateFor >= 3) {
                    a.late = 0;
                }
            }
        } else {
            g_steerArt[p].on = false;
            if (state < 3) {
                g_steerArt[p].colour = -1, g_steerArt[p].colouring = false;
            }
        }
        // (the game's own number of it, which the button that chose the fighter had set: ours until the match has begun with it)
        if (here && state >= 3 && g_steerArt[p].colour >= 0 && Ram8(sfiii3::kLocked[0]) != 0xFF && Ram8(sfiii3::kLocked[1]) != 0xFF) {
            SetRam8(sfiii3::kSelectColour[p], static_cast<uint8_t>(g_steerArt[p].colour));
        }
        if (state != 2) {
            if (s.began && state >= 3) {
                SetFeatureValue(kLast[p], (g_secret[p] >= 0 ? SecretPlace(p) : at) + 1);
            }
            const bool starts = s.starts;
            s = {};
            s.starts = starts;
            continue;
        }
        g_secret[p] = s.special == kSoloGill ? 0 : s.special == kSoloShin ? 15 : -1;
        if (s.taken) { // (the button for the game, long enough for it to hear; nothing else until it goes on)
            m.players[p] = static_cast<uint16_t>((m.players[p] & ~0x3FF) | (s.taken <= 6 ? s.button : 0));
            if (++s.taken > 60) { // (not heard: chosen again)
                s.taken = 0;
            }
            continue;
        }
        constexpr uint16_t kStick = 15, kPunches = 0x3F0; // (system.h: the ways, then the six buttons)
        uint16_t &held = m.players[p];
        const uint16_t ways = held & kStick;
        const unsigned way = s.steps.Step(ways, m.frame);
        s.want = way ? way : s.want;
        uint16_t buttons = held & kPunches;
        const uint16_t tapped = buttons & ~s.was;
        s.was = buttons;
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
            if (last - 1 == kSoloGill || last - 1 == kSoloShin) { // (the game's cursor under them)
                s.special = last - 1;
                go(SoloPlace(last - 1 == kSoloGill ? "urien" : "gouki"));
            } else {
                go(last >= 2 && last <= kSoloRows * kSoloColumns && kSoloGrid[(last - 1) / kSoloColumns][(last - 1) % kSoloColumns] ? last - 1 : SoloPlace(p ? "ken" : "ryu")); // (never yet: Ryu, and Ken)
            }
            continue;
        }
        const auto take = [&](uint16_t button) {
            s.taken = 1, s.button = button, s.picked = 0, s.want = 0, s.late = 0;
            SetFeatureValue(kLast[p], (g_secret[p] >= 0 ? SecretPlace(p) : at) + 1);
            held &= static_cast<uint16_t>(~kPunches); // (given from the next frame on)
        };
        if (s.picked && s.to == at) { // (random was chosen: to someone, then the button)
            s.wait = 0;
            held &= static_cast<uint16_t>(~kPunches);
            if (++s.picked > 6) {
                take(s.button);
            }
            continue;
        }
        if (s.wait) {
            s.wait--;
            s.late |= tapped;
            held &= static_cast<uint16_t>(~kPunches);
            continue;
        }
        if (s.to >= 0 && s.to != at) {
            s.late |= tapped;
            go(s.to);
            continue;
        }
        s.to = -1;
        if (s.late) {
            buttons |= s.late;
            held |= s.late;
            if (++s.lateFor >= 3) {
                s.late = 0, s.lateFor = 0;
            }
        }
        if (s.special == kSoloRandom && buttons) {
            static uint32_t dice = static_cast<uint32_t>(std::time(nullptr));
            dice = dice * 1664525u + 1013904223u + m.players[0];
            s.button = buttons, s.picked = 1, s.special = -1;
            int left = static_cast<int>((dice >> 9) % 19), one = 0; // (one of the 19: not the hidden two)
            for (int i = 0; i < kSoloRows * kSoloColumns; i++) {
                if (kSoloGrid[i / kSoloColumns][i % kSoloColumns] && i != kSoloRandom && i != kSoloGill && i != kSoloShin && left-- == 0) {
                    one = i;
                }
            }
            go(one);
            continue;
        }
        if (buttons) {
            take(buttons);
            continue;
        }
        if (const unsigned step = stepping ? 0 : s.want) {
            s.want = 0;
            const int from = s.special >= 0 ? s.special : at;
            int row = from / kSoloColumns, column = from % kSoloColumns;
            if (const int by = (step & 1 ? 1 : 0) - (step & 2 ? 1 : 0)) {
                do { // (over the empty places)
                    column = (column + by + kSoloColumns) % kSoloColumns;
                } while (!kSoloGrid[row][column]);
            }
            row = (row + (step & 8 ? 1 : 0) - (step & 4 ? 1 : 0) + kSoloRows) % kSoloRows; // (rows from the lowest)
            while (!kSoloGrid[row][column]) { // (a shorter row: its last)
                column--;
            }
            const int to = row * kSoloColumns + column;
            s.special = to == kSoloRandom || to == kSoloGill || to == kSoloShin ? to : -1;
            if (to != from) {
                Heard(0);
            }
            if (const int under = to == kSoloGill ? SoloPlace("urien") : to == kSoloShin ? SoloPlace("gouki") : to; under != kSoloRandom && under != at) { // (for the hidden two the game's cursor is on Urien and Akuma)
                go(under);
            }
        }
    }
}

} // namespace cps3recomp
