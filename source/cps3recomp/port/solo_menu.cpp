// SPDX-License-Identifier: GPL-3.0-only
// solo: the Solo Edition's own menus (solo_menu.h)
#include "solo_menu.h"
#include "solo_signs.h"

#include "../recomp-common/menu.h"
#include "../recomp-common/text.h"
#include "../runtime/game.h"

#include <random>
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <tuple>

#include "solo_help.inc"
#include "solo_moves.inc"

namespace port {
// (the checks: menus photographed at rest; not when filmed, SOLO_FILM: frontend_sdl.cpp)
static const char *StillShot() {
    return getenv("SOLO_FILM") ? nullptr : getenv("CPS3RECOMP_WINDOW_SHOT");
}

namespace {
#include "solo_letters.inc"
#if __has_include("solo_logo_own.inc")
#include "solo_logo_own.inc" // (the player's own picture: assets/solo/own_logo.py)
#else
#include "solo_logo.inc"
#endif


using cps3recomp::FeatureOn;
using cps3recomp::FeatureSetting;
using cps3recomp::g_solo;
using cps3recomp::SetFeatureValue;

constexpr int kFadeSteps = 14, kFadeStepTime = 16; // (what leaves the menus, going down to black in steps: under a quarter of a second)
// What moves (milliseconds): the main menu's streak painted on and the last one drying off, a page's rows coming in (each a little after the one above), a value
// changed, and the light that crosses the chosen row once in a while
constexpr double kPaint = 190, kDry = 170, kCome = 140, kNext = 16, kChange = 110, kGlintFirst = 1300, kGlintEvery = 3400, kGlint = 420, kTurn = 160, kDim = 140, kMoving = 330, kIntro = 1000;
constexpr int kDrift = 80;      // (the backdrop's rays move on every so many milliseconds)

// ---- How it looks: solo_look.ini's names, and what they are without it ----
std::map<std::string, int> g_look = {
    {"title_y", 14},       // a page's name
    {"rows_y", 48},        // the first row can begin here (pause and options); a short list stands lower
    {"row_step", 17},      // from a row to the next
    {"main_rows_y", 84},   // the main menu's: a straight column under the middle of the logo (user, 2026-12-26)
    {"main_row_step", 20},
    {"main_side", 280},    // its dark side: where the slanted edge meets the top of the picture
    {"main_help_y", 210},  // what the chosen row is
    {"logo_x", 18},
    {"help_y", 190},       // the line that says what the chosen row does
    {"hint_y", 206},       // the buttons
    {"dim", 165},          // how dark the fight behind is (0-255)
    {"panel_dim", 120},    // ... and darker still by so much behind a move list
    {"logo_y", 7},        // the logo over the main menu
    {"moves_wide", 262},   // the move list, from its names to the end of its moves
    {"ground_dark", 0x0C0304},  // colours: RRGGBB, those of the logo. The rays behind the main menu, from their dark to their light
    {"ground_middle", 0x4A0704},
    {"ground_light", 0xA81A04},
    {"ground_blue_dark", 0x03040C}, // ... and in blue, behind Training
    {"ground_blue_middle", 0x0A2350},
    {"ground_blue_light", 0x2458A8},
    {"streak_light", 0xE0370A}, // the streak behind the main menu's chosen row and the pages' names, from its top down
    {"streak_middle", 0xB81503},
    {"streak_low", 0x7E0A02},
    {"blue_light", 0x4A80C6}, // the logo's blue: the opponent's side
    {"blue_middle", 0x25579C},
    {"blue_low", 0x163868},
    {"rim_blue", 0x2A5CA2},
    {"rim", 0x9C4A12},     // the thin line round the chosen words, outside their dark one
    {"lamp", 0xC40F02},    // a button pressed, as they are set
    {"easy", 0x7FD858},    // how hard a fighter is
    {"medium", 0xFBB03A},
    {"hard", 0xFF5A3C},
    {"white", 0xF4F0EA},
    {"grey", 0xBCC0CB},
    {"dark", 0x0A0304},
    {"gold", 0xFBC308},    // settings' values
    {"punch", 0xC40F02},   // the buttons' signs
    {"kick", 0x2F6BB0},
};
std::filesystem::file_time_type g_lookTime{};

int Look(const char *name) {
    const auto it = g_look.find(name);
    return it == g_look.end() ? 0 : it->second;
}
uint32_t Colour(const char *name) { // (the picture's own order: red in the low byte)
    const uint32_t c = static_cast<uint32_t>(Look(name));
    return 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
}
std::filesystem::path Beside(const char *name) {
    const char *base = SDL_GetBasePath();
    return std::filesystem::u8path(std::string(base ? base : "") + name);
}

// ---- Drawing ----
struct Paper {
    uint32_t *px;
    int w, h;

    void Blend(int x, int y, uint32_t colour, int alpha = 255) const {
        if (x < 0 || y < 0 || x >= w || y >= h || alpha <= 0) {
            return;
        }
        uint32_t &to = px[static_cast<size_t>(y) * w + x];
        if (alpha >= 255) {
            to = 0xFF000000u | colour;
            return;
        }
        uint32_t out = 0xFF000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            const int a = static_cast<int>(to >> shift & 0xFF), b = static_cast<int>(colour >> shift & 0xFF);
            out |= static_cast<uint32_t>(a + (b - a) * alpha / 255) << shift;
        }
        to = out;
    }
    void Fill(int x0, int y0, int x1, int y1, uint32_t colour, int alpha = 255) const {
        x0 = std::max(x0, 0), x1 = std::min(x1, w);
        for (int y = std::max(y0, 0); y < std::min(y1, h) && x0 < x1; y++) {
            if (alpha >= 255) {
                std::fill(px + static_cast<size_t>(y) * w + x0, px + static_cast<size_t>(y) * w + x1, 0xFF000000u | colour);
                continue;
            }
            for (int x = x0; x < x1; x++) {
                Blend(x, y, colour, alpha);
            }
        }
    }
    // A band whose ends lean as the letters do: a column further right every 2 lines up
    void Band(int x0, int y0, int x1, int y1, uint32_t colour, int alpha = 255, bool leanLeft = true) const {
        for (int y = y0; y < y1; y++) {
            const int lean = (y1 - 1 - y) / 2;
            Fill(leanLeft ? x0 + lean : x0, y, x1 + lean, y + 1, colour, alpha);
        }
    }
};

enum class Face { Small, Bold, Large, Huge };
int Tall(Face face) { // (a letter's lines above the baseline; the small lettering has two more under it)
    return face == Face::Small ? 7 : face == Face::Bold ? 11 : face == Face::Large ? 17 : 28;
}
const Letter *Find(char c, Face face) {
    if (face != Face::Small) {
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }
    const auto in = [c](const auto &letters) -> const Letter * {
        for (const Letter &l : letters) {
            if (l.c == c) {
                return &l;
            }
        }
        return nullptr;
    };
    return face == Face::Small ? in(kSmall) : face == Face::Bold ? in(kBold) : face == Face::Large ? in(kLarge) : in(kHuge);
}
int Gap(Face face) {
    return face == Face::Huge || face == Face::Large ? 2 : 1;
}
int WordWidth(const std::string &word, Face face = Face::Bold) {
    int width = 0;
    for (const char c : word) {
        if (const Letter *l = Find(c, face)) {
            width += l->width + Gap(face);
        }
    }
    return std::max(0, width - Gap(face));
}
uint32_t Darker(uint32_t c, int of256) {
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        out |= ((c >> shift & 0xFF) * static_cast<uint32_t>(of256) >> 8) << shift;
    }
    return out;
}
// A word with a dark edge at its right and below, the two heavy faces slanting; those are a shade darker in their lower
// part, the line between the shades checked.
int Word(const Paper &p, int x, int y, const std::string &word, uint32_t colour, Face face = Face::Bold) {
    static constexpr int kCover[4] = {0, 92, 174, 255}; // (the edges of the curves are part letter, part what is behind)
    const int tall = Tall(face), from = x, shade = tall * 7 / 10;
    const uint32_t edge = Colour("dark"), low = Darker(colour, 220);
    for (int pass = 0; pass < 2; pass++) {
        x = from;
        for (const char c : word) {
            const Letter *l = Find(c, face);
            if (!l) {
                continue;
            }
            for (int ly = 0; ly < tall + (face == Face::Small ? 2 : 0); ly++) {
                for (int lx = 0; l->lines[ly][lx]; lx++) {
                    const int cover = l->lines[ly][lx] - '0';
                    if (!cover) {
                        continue;
                    }
                    const int px = x + lx, py = y + ly;
                    if (pass) {
                        const bool lower = face != Face::Small && (ly > shade || (ly == shade && (px & 1)));
                        p.Blend(px, py, lower ? low : colour, kCover[cover]);
                    } else if (cover > 1) {
                        p.Blend(px + 1, py + 1, edge);
                        if (face == Face::Small) {
                            p.Blend(px, py + 1, edge);
                            p.Blend(px + 1, py, edge);
                        } else if (face == Face::Bold) { // (a dark line all round)
                            for (int j = -1; j <= 1; j++) {
                                for (int i = -1; i <= 1; i++) {
                                    p.Blend(px + i, py + j, edge);
                                }
                            }
                        } else if (face == Face::Large) {
                            p.Blend(px + 2, py + 2, edge);
                        }
                    }
                }
            }
            x += l->width + Gap(face);
        }
    }
    return x - from - Gap(face);
}
int SmallWidth(const std::string &text) {
    return WordWidth(text, Face::Small);
}
void Small(const Paper &p, int x, int y, const std::string &text, uint32_t colour) {
    Word(p, x, y, text, colour, Face::Small);
}
// Where a word starts to stand about a middle: by what is drawn of it, as the heavy faces lean out over their widths
int StartAbout(int cx, const std::string &word, Face face) {
    int x = 0, first = 1 << 16, last = -1;
    for (const char c : word) {
        if (const Letter *l = Find(c, face)) {
            for (int ly = 0; ly < Tall(face); ly++) {
                for (int lx = 0; l->lines[ly][lx]; lx++) {
                    if (l->lines[ly][lx] > '1') {
                        first = std::min(first, x + lx), last = std::max(last, x + lx);
                    }
                }
            }
            x += l->width + Gap(face);
        }
    }
    return last < 0 ? cx : cx - (first + last + 1) / 2;
}
// A word about a middle
void Middle(const Paper &p, int cx, int y, const std::string &word, uint32_t colour, Face face = Face::Bold) {
    Word(p, face == Face::Small ? cx - WordWidth(word, face) / 2 : StartAbout(cx, word, face), y, word, colour, face);
}
// From 0 to 1, fast at first
double Eased(double age, double time) {
    const double left = 1 - std::clamp(age / time, 0.0, 1.0);
    return 1 - left * left * left;
}
// The chosen row's words, in the logo's gold with a dark line round them, and a thin quiet one round that. `glint`
// (0-1): how far a light has crossed them; lit: all of them light, for a moment (chosen)
void Gold(const Paper &p, int x, int y, const std::string &word, Face face, double glint, bool lit, bool cool = false) {
    // (shaded as the logo's letters are, in flat bands: gold above going to orange below, a light line along the tops and
    // a dark one along the feet)
    static constexpr uint32_t kShades[] = {0xFBC308, 0xFBC308, 0xFAAA08, 0xFA9408, 0xFB7806, 0xFB5E04}, kTop = 0xFDE58C, kUnder = 0xDC4204;
    // (cool: the silver going to blue of the logo's second line, for the opponent and for what is set)
    static constexpr uint32_t kSilver[] = {0xEFEDE9, 0xEFEDE9, 0xDADCE2, 0xBCC0CB, 0x9BAAC4, 0x7593BA}, kSilverTop = 0xFFFFFF, kSilverUnder = 0x3A6CB0;
    static constexpr int kCover[4] = {0, 92, 174, 255};
    const auto paint = [](uint32_t c) { return 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF); };
    const int tall = Tall(face), wide = WordWidth(word, face), rim = face >= Face::Large ? 2 : 1;
    const uint32_t dark = Colour("dark");
    const auto each = [&](const auto &dot) {
        int at = x;
        for (const char c : word) {
            if (const Letter *l = Find(c, face)) {
                for (int ly = 0; ly < tall; ly++) {
                    for (int lx = 0; l->lines[ly][lx]; lx++) {
                        if (const int cover = l->lines[ly][lx] - '0') {
                            const auto full = [&](int gx, int gy) {
                                return gx >= 0 && gy >= 0 && gy < tall && gx < static_cast<int>(strlen(l->lines[gy])) && l->lines[gy][gx] > '1';
                            };
                            const auto level = [&](int side) { // (part of an edge at least four pixels long: a slope's steps are none)
                                int run = 0;
                                const auto edge = [&](int gx) { return full(gx, ly) && !full(gx, ly + side); };
                                for (int gx = lx; edge(gx); gx--) {
                                    run++;
                                }
                                for (int gx = lx + 1; edge(gx); gx++) {
                                    run++;
                                }
                                return run >= 4;
                            };
                            dot(at + lx, y + ly, cover, ly < tall / 4 && level(-1) ? 1 : ly >= tall * 3 / 4 && level(1) ? -1 : 0);
                        }
                    }
                }
                at += l->width + Gap(face);
            }
        }
    };
    const auto round = [&](int far, int dx, int dy, uint32_t colour) { // (every place so near a letter)
        each([&](int px, int py, int, int) {
            for (int j = -far; j <= far; j++) {
                for (int i = -far; i <= far; i++) {
                    if (std::abs(i) + std::abs(j) <= 2 * far - (far > 1)) {
                        p.Blend(px + i + dx, py + j + dy, colour);
                    }
                }
            }
        });
    };
    round(rim, 1, 1, dark);
    round(rim, 2, 2, dark);
    if (face != Face::Small) { // (the quiet line: only round the outside, a letter's own holes are left dark)
        const int w = wide + tall + 16, h = tall + 8, x0 = x - 4, y0 = y - 4;
        std::vector<uint8_t> spot(static_cast<size_t>(w) * h); // (1: a letter or its dark line, 2: outside)
        each([&](int px, int py, int, int) {
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    if (const int sx = px + i - x0, sy = py + j - y0; sx >= 0 && sy >= 0 && sx < w && sy < h) {
                        spot[static_cast<size_t>(sy) * w + sx] = 1;
                    }
                }
            }
        });
        std::vector<int> next = {0};
        spot[0] = 2;
        while (!next.empty()) {
            const int at = next.back();
            next.pop_back();
            const auto go = [&](int to, bool in) {
                if (in && !spot[static_cast<size_t>(to)]) {
                    spot[static_cast<size_t>(to)] = 2;
                    next.push_back(to);
                }
            };
            go(at - 1, at % w > 0), go(at + 1, at % w < w - 1), go(at - w, at >= w), go(at + w, at < w * (h - 1));
        }
        round(2, 0, 0, Colour(cool ? "rim_blue" : "rim"));
        for (int i = 0; i < w * h; i++) {
            if (!spot[static_cast<size_t>(i)]) {
                p.Blend(x0 + i % w, y0 + i / w, dark);
            }
        }
    }
    round(1, 0, 0, dark);
    each([&](int px, int py, int cover, int edge) {
        const int shade = std::min((py - y) * 6 / tall, 5), behind = static_cast<int>(glint * (wide + 30)) - (px - x + (py - y) / 3);
        const bool light = lit || (glint >= 0 && ((behind >= 0 && behind < 7) || (behind >= 10 && behind < 12)));
        p.Blend(px, py, light ? 0xFFFFFFFFu : paint(edge > 0 ? (cool ? kSilverTop : kTop) : edge < 0 && rim > 1 ? (cool ? kSilverUnder : kUnder) : (cool ? kSilver : kShades)[shade]), kCover[cover]);
    });
}
void MiddleGold(const Paper &p, int cx, int y, const std::string &word, Face face, double glint, bool lit, bool cool = false) {
    Gold(p, StartAbout(cx, word, face), y, word, face, glint, lit, cool);
}
// The streak behind the main menu's chosen row and the pages' names: a stroke of a dry brush, line by line, each its own
// length, the ends thinning out in checks; the lengths breathe a little with `beat`. It is painted on in one swipe, `painted`
// from 0 to 1, some bristles ahead of others with their tips alight, and dries off the same way, `gone` from 0 to 1.
// `way`: 1 the brush goes to the right, -1 to the left
void Streak(const Paper &p, int cx, int wide, int y0, int y1, int beat, double painted = 1, double gone = 0, int way = 1, bool cool = false) {
    if (painted <= 0) {
        return;
    }
    const uint32_t shades[3] = {Colour(cool ? "blue_light" : "streak_light"), Colour(cool ? "blue_middle" : "streak_middle"), Colour(cool ? "blue_low" : "streak_low")};
    const double tall = y1 - y0;
    constexpr double kApart = 0.45; // (how far the last bristle is behind the first, of the whole)
    for (int y = y0; y < y1; y++) {
        const int line = y - y0;
        const auto dice = [&](uint32_t seed) {
            uint32_t n = (static_cast<uint32_t>(line) * 4 + seed) * 2654435761u;
            return n ^ n >> 15;
        };
        const double off = std::fabs((line + 0.5) / tall * 2 - 1), body = 0.55 + 0.45 * (1 - off * off * off);
        const auto reach = [&](uint32_t seed) {
            const uint32_t n = dice(seed);
            return wide / 2.0 * (0.62 + 0.38 * ((n & 0xFFF) / 4095.0)) * body + 4 * std::sin(beat * 0.35 + (n >> 12 & 63));
        };
        const auto along = [&](double done, uint32_t seed) { // (this bristle's own way through the swipe)
            return std::clamp(done * (1 + kApart) - kApart * ((dice(seed) >> 4 & 0xFF) / 255.0), 0.0, 1.0);
        };
        const int lean = static_cast<int>((y1 - y) * 0.3) - 3;
        const double left = cx - reach(0) + lean, right = cx + reach(1) + lean, head = along(painted, 2), tail = along(gone, 3);
        const double from = way > 0 ? left + (right - left) * tail : right - (right - left) * head;
        const double to = way > 0 ? left + (right - left) * head : right - (right - left) * tail;
        const double ends = std::min(wide * 0.21, (to - from) * 0.45);
        const uint32_t colour = shades[line < tall * 0.2 ? 0 : line < tall * 0.6 ? 1 : 2];
        for (int x = static_cast<int>(from); x < to; x++) {
            const bool wet = head < 1 && (way > 0 ? to - x : x - from) < 7;
            const double in = std::min(x - from, to - x) / std::max(ends, 1.0);
            if (!wet && ((in < 0.33 && ((x + y) & 1)) || (in < 0.12 && ((x / 2 + y) & 1)))) {
                continue;
            }
            p.Blend(x, y, colour);
        }
    }
}
// From one picture to the next, fading. `done`: 0-1. `old`: what the picture was (nullptr: the picture goes down to black)
void Dissolve(const Paper &p, double done, const uint32_t *old) {
    const int left = static_cast<int>(255 * (1 - std::clamp(done, 0.0, 1.0)));
    if (!old) {
        p.Fill(0, 0, p.w, p.h, 0xFF000000u, 255 - left);
        return;
    }
    for (int i = 0; i < p.w * p.h; i++) {
        p.Blend(i % p.w, i / p.w, old[i], left);
    }
}
int StreakWide(const std::string &word) { // (as wide as the word needs)
    return WordWidth(word, Face::Large) * 3 / 2 + 130;
}
// A page's name on its streak; `open`: how far that is painted
void Title(const Paper &p, int cx, const std::string &name, double open, int beat) {
    const int y = Look("title_y"), wide = StreakWide(name);
    Streak(p, cx, wide, y - 5, y + 21, beat, open);
    Middle(p, cx, y, name, Colour("white"), Face::Large);
}

// ---- The stick's directions, 9 x 9: the way the joystick is pushed ----
// A slider: a leaning track filled as far as its handle, `level` of 10
constexpr int kSlider = 90;
void Slider(const Paper &p, int x, int y, int level, bool on) {
    constexpr int kTall = 7;
    const uint32_t dark = Colour("dark"), empty = Colour("streak_low");
    const int at = level * kSlider / 10;
    const auto lean = [](int row) { return (kTall - 1 - row) / 2; };
    for (int row = -1; row <= kTall; row++) { // (the dark line round it, then the track)
        p.Fill(x + lean(row) - 1, y + row, x + lean(row) + kSlider + 1, y + row + 1, dark);
    }
    for (int row = 0; row < kTall; row++) {
        p.Fill(x + lean(row), y + row, x + lean(row) + kSlider, y + row + 1, empty, on ? 200 : 110);
        p.Fill(x + lean(row), y + row, x + lean(row) + at, y + row + 1, Colour(on ? "gold" : "white"));
    }
    for (int row = -3; row < kTall + 3; row++) { // (the handle)
        const bool end = row == -3 || row == kTall + 2;
        const int from = x + lean(row) + at - 3;
        p.Fill(from, y + row, from + 6, y + row + 1, dark);
        if (!end) {
            p.Fill(from + 1, y + row, from + 5, y + row + 1, Colour("white"));
        }
    }
}
void Arrow(const Paper &p, int x, int y, int dx, int dy, uint32_t colour) {
    ArrowPixels(dx, dy, [&](int px, int py, bool shadow) { p.Blend(x + px, y + py, shadow ? Colour("dark") : colour); });
}
// A button: a filled round with its letter, as the game's own move lists show punches and kicks
int Button(const Paper &p, int x, int y, char letter, int count) {
    const uint32_t colour = Colour(letter == 'P' ? "punch" : "kick");
    for (int i = 0; i < count; i++, x += 13) {
        static constexpr int kIn[11] = {3, 2, 1, 0, 0, 0, 0, 0, 1, 2, 3};
        for (int row = 0; row < 11; row++) {
            p.Fill(x + kIn[row], y - 1 + row, x + 11 - kIn[row], y + row, colour);
        }
        const auto &glyph = recomp::text::kFont[letter - 32];
        for (int col = 0; col < 5; col++) {
            for (int row = 0; row < 7; row++) {
                if (glyph[col] >> row & 1) {
                    p.Blend(x + 3 + col, y + 1 + row, 0xFFFFFFFFu);
                }
            }
        }
    }
    return x;
}
// A move's input ("QCF x2 + P"), drawn as arrows and buttons for someone facing right; words where there is no sign for it
int Input(const Paper &p, int x, int y, const std::string &input) {
    using Way = std::vector<std::pair<int, int>>;
    static const std::map<std::string, Way> kWays = {
        {"QCF", {{0, 1}, {1, 1}, {1, 0}}},
        {"QCB", {{0, 1}, {-1, 1}, {-1, 0}}},
        {"DP", {{1, 0}, {0, 1}, {1, 1}}},
        {"HCF", {{-1, 0}, {-1, 1}, {0, 1}, {1, 1}, {1, 0}}},
        {"HCB", {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}}},
        {"B", {{-1, 0}}}, {"F", {{1, 0}}}, {"D", {{0, 1}}}, {"U", {{0, -1}}},
    };
    std::vector<std::string> words;
    for (size_t at = 0; at < input.size();) {
        const size_t end = std::min(input.find(' ', at), input.size());
        if (end > at) { // (what is in brackets is said as the rest is)
            const size_t from = at + (input[at] == '('), to = end - (input[end - 1] == ')');
            words.push_back(input.substr(from, to - from));
        }
        at = end + 1;
    }
    const uint32_t white = Colour("white"), grey = Colour("grey");
    const auto say = [&](const std::string &text, uint32_t colour) {
        Small(p, x, y + 1, text, colour);
        x += SmallWidth(text) + 5;
    };
    for (size_t i = 0; i < words.size(); i++) {
        std::string word = words[i];
        if (word == "charge") {
            say("hold", grey);
            continue;
        }
        const bool then = word.size() > 1 && word.back() == ',';
        if (then) {
            word.pop_back();
        }
        if (const auto way = kWays.find(word); way != kWays.end()) {
            const int times = i + 1 < words.size() && words[i + 1] == "x2" ? 2 : 1;
            for (int n = 0; n < times; n++) {
                for (const auto &[dx, dy] : way->second) {
                    Arrow(p, x, y, dx, dy, white);
                    x += 11;
                }
                x += 3;
            }
            i += times - 1;
            if (then) {
                say("then", grey);
            }
        } else if (word == "P" || word == "K" || word == "PPP" || word == "KKK") {
            x = Button(p, x, y, word[0], static_cast<int>(word.size())) + 3;
        } else if (word == "360" || word == "720") {
            say(word == "360" ? "full circle" : "two full circles", white);
        } else if (word != "+") {
            say(word, grey);
        }
    }
    return x; // (where it ends)
}

// The ground of the menus: rays bursting from behind the logo and moving slowly out, as on the game's own versus screen.
// Few shades, two of them checked together only just where they meet. Three layers of random strength are laid out by the
// way from the middle (joining round the circle) and by how far out (in its logarithm, so the rays widen as they go)
// (risen: how far its light has come up, 0-1; cool: in blue; from: the column the rays come from, the middle if none)
void Ground(const Paper &p, int drift, bool behindWords, double risen = 1, bool cool = false, int from0 = -1) {
    static constexpr int kLast = 11, kHalf = 6; // (the shades: twelve, from the dark colour to the light one)
    const uint32_t from[3] = {Colour(cool ? "ground_blue_dark" : "ground_dark"), Colour(cool ? "ground_blue_middle" : "ground_middle"), Colour(cool ? "ground_blue_light" : "ground_light")};
    std::array<uint32_t, kLast + 1> shades{};
    for (int i = 0; i <= kLast; i++) {
        const uint32_t a = from[i >= kHalf], b = from[1 + (i >= kHalf)];
        const int part = i < kHalf ? i : i - kHalf, whole = i < kHalf ? kHalf : kLast - kHalf;
        shades[static_cast<size_t>(i)] = 0xFF000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            const int low = static_cast<int>(a >> shift & 0xFF), high = static_cast<int>(b >> shift & 0xFF);
            shades[static_cast<size_t>(i)] |= static_cast<uint32_t>(low + (high - low) * part / whole) << shift;
        }
    }
    static constexpr int kLayers = 3, kOut = 16;
    static constexpr struct { int round; float out, speed, weight; } kLayer[kLayers] = {{46, 1.3f, 1.0f, 0.55f}, {110, 1.9f, 1.7f, 0.30f}, {230, 2.4f, 2.3f, 0.15f}};
    static const std::vector<float> dice = [] {
        std::vector<float> out;
        uint32_t n = 20251225;
        for (int i = 0; i < (46 + 110 + 230) * kOut; i++) {
            n ^= n << 13, n ^= n >> 17, n ^= n << 5;
            out.push_back(static_cast<float>(n >> 8 & 0xFFFF) / 65535.0f);
        }
        return out;
    }();
    struct Spot { // (what of a pixel never changes)
        struct { uint16_t a, b; float part, out; } layer[kLayers];
        float base, reach, under;
    };
    // (kept for each place the rays come from: making it takes longer than a frame, and two screens may take turns)
    struct Kept {
        std::vector<Spot> spots;
        int spotsWide = 0, spotsHigh = 0;
        std::vector<uint32_t> made; // (drawn once for each step of the rays)
        int madeDrift = -1, madeWide = 0;
        bool madeBehind = false;
        double madeRisen = -1;
        std::array<uint32_t, kLast + 1> madeShades{};
    };
    static std::map<int, Kept> all;
    auto &[spots, spotsWide, spotsHigh, made, madeDrift, madeWide, madeBehind, madeRisen, madeShades] = all[from0];
    const bool moved = p.w != spotsWide || p.h != spotsHigh;
    if (moved) {
        spotsWide = p.w, spotsHigh = p.h;
        spots.assign(static_cast<size_t>(p.w) * p.h, {});
        const float cx = from0 < 0 ? p.w / 2.0f : static_cast<float>(from0), cy = 60;
        for (int y = 0; y < p.h; y++) {
            for (int x = 0; x < p.w; x++) {
                Spot &s = spots[static_cast<size_t>(y) * p.w + x];
                const float dx = x - cx, dy = (y - cy) * 1.15f, r = std::sqrt(dx * dx + dy * dy) + 1, glow = std::exp(-r / 85);
                float way = std::atan2(dy, dx) / 6.2831853f;
                way -= std::floor(way);
                for (int i = 0; i < kLayers; i++) {
                    const float at = way * kLayer[i].round, part = at - std::floor(at);
                    s.layer[i].a = static_cast<uint16_t>(static_cast<int>(at) % kLayer[i].round);
                    s.layer[i].b = static_cast<uint16_t>((s.layer[i].a + 1) % kLayer[i].round);
                    s.layer[i].part = part * part * (3 - 2 * part);
                    s.layer[i].out = std::log(r) * kLayer[i].out;
                }
                s.base = 0.12f + 0.80f * glow;
                s.reach = (0.55f + 0.5f * glow) * std::min(r / 40, 1.0f);
                // (darker under the main menu's words)
                s.under = from0 >= 0 ? 1 : 1 - 0.45f * std::clamp((y - 105) / 70.0f, 0.0f, 1.0f) * std::clamp(1.3f - std::fabs(dx) / 130, 0.0f, 1.0f);
            }
        }
    }
    if (!moved && shades == madeShades && risen == madeRisen && drift == madeDrift && behindWords == madeBehind && p.w == madeWide && made.size() == spots.size()) {
        std::copy(made.begin(), made.end(), p.px);
        return;
    }
    madeShades = shades, madeRisen = risen, madeDrift = drift, madeBehind = behindWords, madeWide = p.w;
    float gone[kLayers];
    for (int i = 0; i < kLayers; i++) { // (each layer comes round again after kOut)
        gone[i] = static_cast<float>(std::fmod(drift * 0.012 * kLayer[i].speed, kOut));
    }
    for (int y = 0; y < p.h; y++) {
        for (int x = 0; x < p.w; x++) {
            const Spot &s = spots[static_cast<size_t>(y) * p.w + x];
            float sum = 0;
            const float *layer = dice.data();
            for (int i = 0; i < kLayers; i++) {
                const auto &l = s.layer[i];
                const float at = l.out - gone[i] + kOut;
                const int in = static_cast<int>(at);
                float part = at - in;
                part = part * part * (3 - 2 * part);
                const float *near = layer + (in % kOut) * kLayer[i].round, *far = layer + ((in + 1) % kOut) * kLayer[i].round;
                const float n = near[l.a] + (near[l.b] - near[l.a]) * l.part, f = far[l.a] + (far[l.b] - far[l.a]) * l.part;
                sum += kLayer[i].weight * (n + (f - n) * part);
                layer += static_cast<size_t>(kLayer[i].round) * kOut;
            }
            const float light = (s.base + (sum - 0.5f) * s.reach) * (behindWords ? 0.5f : s.under) * static_cast<float>(risen);
            const float at = std::clamp(light * 10.5f, 0.0f, static_cast<float>(kLast));
            int shade = static_cast<int>(at);
            if (at - shade > 0.86f && !((x + y) & 1)) {
                shade++;
            }
            p.px[static_cast<size_t>(y) * p.w + x] = shades[static_cast<size_t>(std::min(shade, kLast))];
        }
    }
    made.assign(p.px, p.px + spots.size());
}
// The fighters' portraits, from the player's own game (solo_portraits.cpp; without the file the menu has none)
struct Portrayed {
    std::string key;
    int w = 0, h = 0;
    std::array<uint32_t, 256> colours{};
    std::vector<uint8_t> dots;
    std::array<uint32_t, 36 * 27> face{}; // (the small one of character select)
};
const std::vector<Portrayed> &Portraits() {
    static const std::vector<Portrayed> all = [] {
        std::vector<Portrayed> out;
        std::ifstream in(std::filesystem::u8path(g_solo.portraits), std::ios::binary);
        if (!in) {
            in.open(Beside("solo_fighters.bin"), std::ios::binary);
        }
        char mark[8] = {};
        uint32_t count = 0;
        if (!in.read(mark, 8) || memcmp(mark, "SOLOFTR2", 8) || !in.read(reinterpret_cast<char *>(&count), 4) || count > 64) {
            return out;
        }
        for (uint32_t i = 0; i < count; i++) {
            Portrayed one;
            char key[9] = {};
            uint16_t size[2] = {};
            if (!in.read(key, 8) || !in.read(reinterpret_cast<char *>(size), 4) || size[0] > 512 || size[1] > 224) {
                break;
            }
            one.key = key, one.w = size[0], one.h = size[1];
            one.dots.resize(static_cast<size_t>(one.w) * one.h);
            if (!in.read(reinterpret_cast<char *>(one.colours.data()), 1024) || !in.read(reinterpret_cast<char *>(one.dots.data()), static_cast<std::streamsize>(one.dots.size())) || !in.read(reinterpret_cast<char *>(one.face.data()), sizeof one.face)) {
                break;
            }
            out.push_back(std::move(one));
        }
        return out;
    }();
    return all;
}
// One of them from the left edge, or turned round from the right one, `by` further right. `paint`: its shape in that colour
void Portrait(const Paper &p, const std::string &key, bool right, int by, uint32_t paint = 0, int alpha = 255) {
    for (const Portrayed &f : Portraits()) {
        if (f.key != key) {
            continue;
        }
        for (int y = 0; y < f.h; y++) {
            const uint8_t *line = f.dots.data() + static_cast<size_t>(y) * f.w;
            for (int x = 0; x < f.w; x++) {
                if (line[x]) {
                    p.Blend((right ? p.w - 1 - x : x) + by, y, paint ? paint : f.colours[line[x]], alpha);
                }
            }
        }
    }
}
uint32_t Dice(int i) {
    const uint32_t n = static_cast<uint32_t>(i + 1) * 2654435761u;
    return n ^ n >> 13;
}
// A few thin faint lines passing as someone comes in from the side; `age` of `kRush` (milliseconds)
constexpr double kRush = 300;
void Rush(const Paper &p, double age, bool right, bool cool) {
    if (age < 0 || age >= kRush) {
        return;
    }
    const double at = age / kRush;
    for (int i = 0; i < 12; i++) {
        const uint32_t n = Dice(i + 100);
        const int y = static_cast<int>(n % static_cast<uint32_t>(p.h)), wide = 50 + static_cast<int>(n >> 9 & 0x7F), gone = static_cast<int>((at * 1.5 - (n >> 17 & 0xFF) / 512.0) * (p.w + wide));
        const int x = right ? p.w - gone : gone - wide;
        p.Fill(x, y, x + wide, y + 1, Colour(cool ? "blue_light" : "streak_light"), static_cast<int>(110 * (1 - at)));
    }
}
// Sparks going up, `clock` in milliseconds: they move with every picture
void Sparks(const Paper &p, double clock, int count, bool cool, int strength) {
    for (int i = 0; i < count; i++) {
        const uint32_t m = Dice(i);
        const double life = 2600 + static_cast<double>(m % 3400), at = std::fmod(clock + static_cast<double>(m >> 8 & 0xFFFF), life) / life;
        const int x = static_cast<int>((m >> 4) % static_cast<uint32_t>(p.w)) + static_cast<int>(std::lround(9 * std::sin(at * 7 + i))), y = p.h - 16 - static_cast<int>(at * (110 + static_cast<int>(m >> 20 & 0x7F)));
        const int large = i % 4 == 0 ? 2 : 1;
        p.Fill(x, y, x + large, y + large, Colour(cool ? at < 0.3 ? "white" : "blue_light" : at < 0.35 ? "gold" : "streak_light"), static_cast<int>(strength * (1 - at)));
    }
}
// The main menu's picture: the ground, and who stands on it for the row chosen (nobody for Options and Quit). `age`: milliseconds
// since they began to show (as the menu opens; from row to row the whole picture fades: Draw); `clock`: the milliseconds the sparks go by
// (whose portrait each row of the main menu shows, -1 nobody: Career, Arcade, Training, Options)
constexpr int kMainFaces[] = {0, 1, 2, -1};
void Scene(const Paper &p, int row, const std::string (&mine)[3], int drift, double risen, double age, double clock, bool lit) {
    const int face = row >= 0 && row < static_cast<int>(std::size(kMainFaces)) ? kMainFaces[row] : -1;
    const bool quiet = face < 0; // (red for every row: user, 2026-12-26)
    const int shown = static_cast<int>(255 * Eased(age, 420));
    Ground(p, drift, quiet, risen, false, p.w * 2 / 3);
    const uint32_t red = Colour("lamp"), white = 0xFFFFFFFFu;
    const auto stand = [&](const std::string &key, bool right, int by, uint32_t behind) {
        Portrait(p, key, right, by - 9, behind, shown); // (its shape again, to the left)
        Portrait(p, key, right, by, 0, shown);
        if (lit) {
            Portrait(p, key, right, by, white, 120);
        }
    };
    if (!quiet) {
        stand(mine[face], true, 12, red);
    }
    Sparks(p, clock, 60, false, quiet ? 110 : 255);
    // (darker towards the foot)
    for (int y = 180; y < p.h; y++) {
        p.Fill(0, y, p.w, y + 1, Colour("dark"), std::min(150, (y - 179) * 7));
    }
}
// ... and the dark side the logo and the rows are on, with the edge character select's band has
int SideEdge(int y) {
    return Look("main_side") - static_cast<int>(std::floor(y * 12.0 / 25));
}
void Side(const Paper &p, int by, double clock) {
    const int glint = static_cast<int>(std::fmod(clock, 3600) * 0.45) - 30; // (a light down the edge now and then)
    const uint32_t dark = Colour("dark"), gold = Colour("gold"), red = Colour("streak_middle"), deep = Colour("streak_low");
    for (int y = 0; y < p.h; y++) {
        const int edge = SideEdge(y) + by;
        p.Fill(0, y, edge, y + 1, dark, 232);
        const int bright = std::max(0, 255 - std::abs(y - glint) * 11);
        p.Fill(edge, y, edge + 2, y + 1, gold);
        p.Fill(edge + 2, y, edge + 5, y + 1, red);
        p.Fill(edge - 1, y, edge + 4, y + 1, 0xFFFFFFFFu, bright);
        p.Fill(edge + 5, y, edge + 7, y + 1, deep);
    }
    // (the bar along the foot, where the chosen row is explained)
    const int foot = Look("main_help_y") - 7;
    p.Fill(0, foot, p.w, p.h, dark);
    p.Fill(0, foot, p.w, foot + 1, red);
}
// `age`: since the menu opened (milliseconds). Its three words fly in one after another: the first from the left, the large
// one from the right, the band from below
int LogoMiddle() { // (of what is drawn of it, not of its picture)
    static const int middle = [] {
        int first = kLogoWidth, last = 0;
        for (int y = 0; y < kLogoHeight; y++) {
            for (int x = 0; x < kLogoWidth; x++) {
                if (kLogo[y][x] != '.') {
                    first = std::min(first, x), last = std::max(last, x);
                }
            }
        }
        return (first + last + 1) / 2;
    }();
    return middle;
}
#ifdef SOLO_OWN_LOGO
// (the player's own logo is one piece: it comes at the screen from close up, lands with a flash and settles)
void DrawLogo(const Paper &p, int x0, int y0, double age) {
    constexpr double kFrom = 80, kFall = 260, kFlash = 200;
    const double at = std::clamp((age - kFrom) / kFall, 0.0, 1.0);
    if (at <= 0) {
        return;
    }
    const double size = 1 + 1.6 * (1 - at) * (1 - at);
    const int alpha = static_cast<int>(255 * std::min(1.0, at * 1.6)), wide = static_cast<int>(kLogoWidth * size), tall = static_cast<int>(kLogoHeight * size);
    const double since = age - kFrom - kFall;
    const int flash = since < 0 || since >= kFlash ? 0 : static_cast<int>(230 * (1 - since / kFlash));
    x0 -= (wide - kLogoWidth) / 2, y0 -= (tall - kLogoHeight) / 2;
    for (int y = 0; y < tall; y++) {
        const char *line = kLogo[std::min(static_cast<int>(y / size), kLogoHeight - 1)];
        for (int x = 0; x < wide; x++) {
            if (const char c = line[std::min(static_cast<int>(x / size), kLogoWidth - 1)]; c != '.') {
                const uint32_t to = kLogoColours[strchr(kLogoKeys, c) - kLogoKeys];
                p.Blend(x0 + x, y0 + y, 0xFF000000u | (to & 0xFF) << 16 | (to & 0xFF00) | (to >> 16 & 0xFF), alpha);
                p.Blend(x0 + x, y0 + y, 0xFFFFFFFFu, flash);
            }
        }
    }
}
#else
void DrawLogo(const Paper &p, int x0, int y0, double age) {
    constexpr int kSecond = 26, kThird = 69; // (the logo's lines where the large word and the band begin: make_menu_art.py)
    const auto far = [&](double after, double way) { return static_cast<int>(std::lround(way * (1 - Eased(age - after, 280)))); };
    const int first = far(80, -p.w * 0.75), second = far(200, p.w * 0.75), third = far(420, p.h);
    for (int ly = 0; ly < kLogoHeight; ly++) {
        const int x = x0 + (ly < kSecond ? first : ly < kThird ? second : 0), y = y0 + (ly < kThird ? 0 : third);
        for (int lx = 0; lx < kLogoWidth; lx++) {
            if (const char c = kLogo[ly][lx]; c != '.') {
                const uint32_t to = kLogoColours[strchr(kLogoKeys, c) - kLogoKeys];
                p.Blend(x + lx, y + ly, 0xFF000000u | (to & 0xFF) << 16 | (to & 0xFF00) | (to >> 16 & 0xFF));
            }
        }
    }
}
#endif

int FindCharacter() {
    const char *name = g_solo.character ? g_solo.character() : nullptr;
    for (size_t i = 0; name && i < std::size(kSoloCharacters); i++) {
        if (!strncmp(name, kSoloCharacters[i].name, strlen(kSoloCharacters[i].name)) && (strcmp(kSoloCharacters[i].name, "Q") || !strcmp(name, "Q"))) {
            return static_cast<int>(i);
        }
    }
    return 0;
}

const char *PageName(SoloMenu::Page page) {
    using Page = SoloMenu::Page;
    switch (page) {
    case Page::Pause: return "PAUSE";
    case Page::Options: return "OPTIONS";
    case Page::Game: return "GAME";
    case Page::Controls: return "CONTROLS";
    case Page::Screen: return "SCREEN";
    case Page::Sound: return "SOUND";
    case Page::Training: return "TRAINING";
    case Page::Train: return "TRAINING";
    case Page::Sparring: return "SPARRING";
    case Page::Again: return "ONE MORE?";
    case Page::Continue: return "CONTINUE?";
    case Page::Moves: return "MOVE LIST";
    case Page::Confirm: return "LEAVE THIS FIGHT?"; // (closing the game: Draw)
    default: return "";
    }
}
} // namespace

void SoloMenu::LoadLook() {
    std::error_code error;
    const std::filesystem::path path = Beside("solo_look.ini");
    const auto time = std::filesystem::last_write_time(path, error);
    if (error || time == g_lookTime) {
        return;
    }
    g_lookTime = time;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos || line[0] == '#') {
            continue;
        }
        std::string name = line.substr(0, equals), value = line.substr(equals + 1);
        name.erase(name.find_last_not_of(" \t") + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        if (const auto it = g_look.find(name); it != g_look.end() && !value.empty()) {
            it->second = static_cast<int>(value[0] == '#' ? strtol(value.c_str() + 1, nullptr, 16) : strtol(value.c_str(), nullptr, 10));
        }
    }
    m_dirty = true;
}

static std::string InSentence(std::string name) { // (a fighter's name as written in one)
    for (size_t i = 1; i < name.size(); i++) {
        name[i] = name[i - 1] == '-' || name[i - 1] == ' ' || name[i - 1] == '.' ? name[i] : static_cast<char>(tolower(name[i]));
    }
    return name;
}
void SoloMenu::Open(Page page) {
    m_stack = {{page, page == Page::Main ? 1 : 0}}; // (on Arcade while Career has nothing behind it)
    m_pending = Do::None;
    m_fade = 0;
    m_moves = FindCharacter();
    m_last.clear();
    std::string against;
    if (int won = 0, lost = 0; page == Page::Main && g_solo.lastFight && g_solo.lastFight(against, won, lost)) {
        for (const SoloCharacter &c : kSoloCharacters) {
            if (against == c.key) {
                m_last = std::string("Last match: ") + (won > lost ? "beat " : "lost to ") + InSentence(c.name) + " " + std::to_string(won) + "-" + std::to_string(lost);
            }
        }
    }
    m_winner.clear(), m_result.clear();
    if ((page == Page::Again || page == Page::Continue) && g_solo.result) { // (the page after a match: who won it, and how)
        std::string me, them;
        int won = 0, lost = 0;
        g_solo.result(me, them, won, lost);
        m_won = won > lost;
        m_winner = m_won ? me : them;
        std::string name = them == "gill" ? "Gill" : "";
        for (const SoloCharacter &c : kSoloCharacters) {
            name = them == c.key ? InSentence(c.name) : name;
        }
        if (!name.empty() && won != lost) {
            m_result = (m_won ? "You beat " + name + " " : name + " beat you ") + std::to_string(std::max(won, lost)) + "-" + std::to_string(std::min(won, lost));
        }
    }
    if (const auto &all = Portraits(); m_mine[0].empty() && all.size() > std::size(m_mine)) { // (four others each time the program starts)
        static const char *asked = getenv("SOLO_FACE"); // (the checks: this one, and the next three)
        std::vector<std::string> may;
        size_t first = 0;
        for (const Portrayed &one : all) {
            if (one.key != "oro") { // (the user would not have them here)
                first = asked && one.key == asked ? may.size() : first;
                may.push_back(one.key);
            }
        }
        if (!asked) {
            std::shuffle(may.begin(), may.end(), std::mt19937(std::random_device{}()));
        }
        for (size_t i = 0; i < std::size(m_mine); i++) {
            m_mine[i] = may[(first + i) % may.size()];
        }
    }
    m_dirty = true;
    m_opened = true; // (its coming in begins with the first pass: Step)
    m_drawn.clear();
    m_direct = false;
    LoadLook();
}
double SoloMenu::Age(uint64_t since) const {
    // (the checks' pictures: everything come to rest, or as it is SOLO_ANIM_AT milliseconds after it began)
    static const double still = !StillShot() ? -1 : getenv("SOLO_ANIM_AT") ? atof(getenv("SOLO_ANIM_AT")) : 100000;
    static const double intro = getenv("SOLO_INTRO_AT") ? atof(getenv("SOLO_INTRO_AT")) : still;
    return still >= 0 ? (since == m_introAt ? intro : still) : static_cast<double>(m_now - since);
}
void SoloMenu::Came(bool back) {
    m_pageAt = m_movedAt = m_now;
    m_changedAt = 0;
    m_pageBack = back;
    m_movedFrom = m_stack.back().row;
    m_before = m_drawn;
    m_scene.clear();
    m_sweeps = !m_before.empty(); // (not as the menus open)
}

std::vector<SoloMenu::Row> SoloMenu::Rows(Page page) const {
    std::vector<Row> rows;
    const auto act = [&](const char *label, const char *help, Do what, bool ask = false) {
        Row r;
        r.label = label, r.help = help, r.act = what, r.ask = ask;
        rows.push_back(r);
    };
    const auto go = [&](const char *label, const char *help, Page to) {
        Row r;
        r.label = label, r.help = help, r.goes = true, r.page = to;
        rows.push_back(r);
    };
    // A setting: its choices as shown, and what each is for the feature (by number, or by name)
    const auto pick = [&](const char *label, const char *help, const std::string &feature, std::vector<std::pair<const char *, int>> choices) {
        const int now = FeatureSetting(feature.c_str());
        size_t at = 0;
        for (size_t i = 0; i < choices.size(); i++) {
            if (choices[i].second == now) {
                at = i;
            }
        }
        Row r;
        r.label = label, r.help = help, r.value = choices[at].first;
        r.change = [feature, choices, at](int by) {
            const int n = static_cast<int>(choices.size());
            SetFeatureValue(feature.c_str(), choices[static_cast<size_t>((static_cast<int>(at) + by + n) % n)].second);
        };
        rows.push_back(r);
    };
    const auto onOff = [&](const char *label, const char *help, const char *feature) { pick(label, help, feature, {{"OFF", 0}, {"ON", 1}}); };
    const auto locked = [&](const char *label, const char *value, const char *help) {
        Row r;
        r.label = label, r.value = value, r.help = help;
        rows.push_back(r);
    };
    const bool training = cps3recomp::TheGame().inTraining && cps3recomp::TheGame().inTraining();
    const bool sparring = cps3recomp::g_solo.sparringOn && cps3recomp::g_solo.sparringOn();
    const auto rank = [&] {
        pick("RANK", "How good your opponent is: like real players of that rank. D is the easiest.", "solo_rank", {{"D", 1}, {"C", 2}, {"B", 3}, {"A", 4}});
    };
    const auto style = [&] {
        static constexpr const char *kStyles[] = {
            "The way good players use that fighter.", "A bit of everything.", "Comes at you and keeps pressing. Block, then hit back.", "Stays back and punishes your misses. Don't swing at the air.",
            "Jumps at you a lot. Hit them out of the air.", "Walks up and throws you. Don't just stand and block.", "Keeps you far away. Get in step by step.", "A different one each match. Find out which."};
        pick("STYLE", kStyles[std::clamp(FeatureSetting("solo_style"), 0, static_cast<int>(std::size(kStyles)) - 1)], "solo_style",
             {{"THEIR OWN", 0}, {"BALANCED", 1}, {"RUSHES IN", 2}, {"WAITS", 3}, {"JUMPS IN", 4}, {"THROWS", 5}, {"KEEPS AWAY", 6}, {"SURPRISE ME", 7}});
    };
    switch (page) {
    case Page::Sparring:
        rank();
        style();
        act("START", "Pick your fighter, then the one you fight against.", Do::Sparring);
        break;
    case Page::Again:
        act("REMATCH", "The same two fighters again.", Do::Restart);
        act("CHARACTER SELECT", "Choose two fighters again.", Do::Select);
        rank();
        style();
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
        break;
    case Page::Continue:
        act("CONTINUE", "Fight the same opponent again. You can change your fighter first.", Do::GoOn);
        act("MAIN MENU", "End this run and go back to the main menu.", Do::Title);
        break;
    case Page::Main:
        // (the order: user, 2026-12-26. Another one: kMainFaces too)
        act("CAREER", "Coming soon: start as a beginner and work your way up.", Do::None); // (nothing behind it yet)
        act("ARCADE", "Fight the computer, one opponent after another.", Do::Arcade);
        go("TRAINING", "Spar with an opponent that plays like a person, or practice alone.", Page::Train);
        go("OPTIONS", "Difficulty, buttons, screen and sound.", Page::Options);
        break;
    case Page::Train:
        go("SPARRING", "A real match against an opponent that plays like a person.", Page::Sparring);
        act("PRACTICE", "No clock and no losing. Pick your fighter, then a partner to practice on.", Do::Training);
        break;
    case Page::Pause:
        act("RESUME", "Back to the fight.", Do::Close);
        go("MOVE LIST", "Your character's special moves and how to do them.", Page::Moves);
        if (training) {
            go("TRAINING", "What your partner does, and what is shown on the screen.", Page::Training);
            act("START OVER", "Both fighters back to where they began.", Do::StartOver);
        } else {
            act("RESTART MATCH", "This match again, from round 1.", Do::Restart);
        }
        act("CHARACTER SELECT", training || sparring ? "Choose two fighters again." : "Start a new arcade run with another fighter.", Do::Select, !training);
        go("OPTIONS", "Difficulty, buttons, screen and sound.", Page::Options);
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title, !training);
        break;
    case Page::Options:
        go("GAME", "How strong the computer is.", Page::Game);
        go("CONTROLS", "Choose which button does what.", Page::Controls);
        go("SCREEN", "Full screen, picture and window.", Page::Screen);
        go("SOUND", "How loud the game is.", Page::Sound);
        break;
    case Page::Game:
        pick("DIFFICULTY", "How strong the computer is. From your next arcade run.", "board_difficulty",
             {{"ARCADE", 0}, {"1 EASIEST", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8 HARDEST", 8}});
        pick("BONUS STAGES", "The car and basketball games between fights. From your next arcade run.", "board_bonus", {{"ARCADE", 0}, {"ON", 1}, {"OFF", 2}});
        locked("FIGHT RULES", "ARCADE", "Always the arcade's, so what you learn here works on Fightcade.");
        break;
    case Page::Controls:
        act("SET BUTTONS", "Press the button you want for each punch and kick.", Do::Buttons);
        locked("PAUSE", "START", "Start stops the fight and opens this menu.");
        locked("MOVE LIST", "BACK OR TAB", "In a fight: the Back button of a controller, or Tab, shows your moves at once.");
        locked("INPUT TIMING", "ARCADE", "Always the arcade's, so what you learn here works on Fightcade.");
        break;
    case Page::Screen: {
        act("FULL SCREEN", "Fill the whole monitor, or play in a window.", Do::FullScreen);
        rows.back().value = fullScreen ? "ON" : "OFF";
        rows.back().change = [](int) {};
        onOff("SCANLINES", "Thin dark lines across the picture, the same as Fightcade's.", "solo_scanlines");
        pick("WINDOW SIZE", "How large the window is. From the next time you start the game.", "window_size", {{"2X", 1}, {"3X", 0}, {"4X", 2}, {"5X", 3}, {"6X", 4}});
        break;
    }
    case Page::Sound:
        for (const auto &[label, help, feature] : {std::tuple{"VOLUME", "How loud the game is.", "solo_volume"}, std::tuple{"MUSIC", "How loud the music is.", "solo_music_volume"},
                                                   std::tuple{"EFFECTS", "How loud hits and voices are.", "solo_effects_volume"}}) {
            Row r; // (a slider: kept as the tenths taken off; it stops at both ends)
            r.level = 10 - std::clamp(FeatureSetting(feature), 0, 10);
            r.label = label, r.help = help, r.value = r.level ? std::to_string(r.level * 10) + "%" : "OFF";
            r.change = [name = feature, level = r.level](int by) { SetFeatureValue(name, 10 - std::clamp(level + by, 0, 10)); };
            rows.push_back(r);
        }
        pick("MENU MUSIC", "The song of the main menu. Random: another one each time you start the game.", "solo_menu_music",
             {{"RANDOM", 0}, {"NEW YORK", 1}, {"DUDLEY", 2}, {"ELENA", 3}, {"MAKOTO", 4}, {"IBUKI", 5}, {"OFF", 6}});
        onOff("MONO", "The same sound in both ears.", "mono_sound");
        break;
    case Page::Training: {
        // (what the partner does: one feature each, only one on at a time)
        static constexpr std::pair<const char *, const char *> kDoes[] = {{"NOTHING", ""}, {"STAND", "dummy_stand"}, {"CROUCH", "dummy_crouch"}, {"JUMP", "dummy_jump"}, {"FIGHT BACK", "dummy_computer"}};
        int at = 0;
        for (int i = 1; i < static_cast<int>(std::size(kDoes)); i++) {
            at = FeatureSetting(kDoes[i].second) ? i : at;
        }
        Row r;
        r.label = "PARTNER", r.value = kDoes[at].first, r.help = "What your partner does.";
        r.change = [at](int by) {
            const int n = static_cast<int>(std::size(kDoes)), next = (at + by + n) % n;
            for (int i = 1; i < n; i++) {
                if (i != next && FeatureSetting(kDoes[i].second)) {
                    SetFeatureValue(kDoes[i].second, 0);
                }
            }
            if (next) {
                SetFeatureValue(kDoes[next].second, 1);
            }
        };
        rows.push_back(r);
        pick("PARTNER BLOCKS", "Whether your partner blocks your attacks.", "dummy_guard", {{"NEVER", 0}, {"ALWAYS", 1}, {"AFTER A HIT", 2}, {"SOMETIMES", 3}});
        pick("PARTNER ESCAPES THROWS", "How often your partner breaks out of your throws.", "dummy_tech", {{"NEVER", 0}, {"HALF THE TIME", 6}, {"ALWAYS", 1}});
        onOff("HEALTH REFILLS", "Health fills up again after each combo.", "health_refill");
        onOff("SUPER REFILLS", "The super bar at the bottom fills up again.", "gauge_refill");
        onOff("SHOW DAMAGE", "How much each combo took.", "damage_readout");
        onOff("SHOW BUTTONS", "Every direction and button you press, and how long you hold it (60 is one second).", "input_display");
        onOff("SHOW HIT BOXES", "Red hits, blue can be hit.", "hit_boxes");
        break;
    }
    case Page::Moves: break;
    case Page::Confirm:
        if (m_asked == Do::Quit) {
            act("NO, STAY", "Back to the main menu.", Do::None);
            act("YES, CLOSE", "See you next time.", Do::Quit);
            break;
        }
        act("NO, KEEP FIGHTING", "Back to the pause menu.", Do::None);
        act("YES, LEAVE", "This fight ends here.", m_asked);
        break;
    }
    return rows;
}

void SoloMenu::Ask(Do what) {
    m_blip = Blip::Choose;
    m_dirty = true;
    if (m_pending != Do::None) {
        return;
    }
    m_pending = what;
    m_fadeFrom = m_now;
}

void SoloMenu::Start() {
    if (!IsOpen()) {
        return;
    }
    if (m_stack.front().page == Page::Pause) {
        m_blip = Blip::Back;
        m_pending = Do::Close;
        m_fadeFrom = 0;
    } else {
        Press(recomp::kMenuConfirm);
    }
}

void SoloMenu::Moves() {
    if (m_pending != Do::None || OnTitle()) {
        return;
    }
    if (!IsOpen()) {
        Open(Page::Pause);
        m_stack.push_back({Page::Moves});
        m_direct = true;
        m_blip = Blip::Choose;
    } else if (m_stack.back().page == Page::Moves) {
        Press(recomp::kMenuBack);
    } else {
        m_stack.push_back({Page::Moves});
        m_blip = Blip::Choose;
        m_dirty = true;
        Came(false);
    }
}

void SoloMenu::Press(unsigned buttons) {
    if (!IsOpen() || m_pending != Do::None || !buttons) {
        return;
    }
    m_dirty = true;
    Place &place = m_stack.back();
    if (m_direct && place.page == Page::Moves && buttons & (recomp::kMenuBack | recomp::kMenuConfirm)) {
        Start();
        return;
    }
    if (buttons & recomp::kMenuBack) {
        if (m_stack.size() > 1) {
            m_blip = Blip::Back;
            m_stack.pop_back();
            Came(true);
        } else if (place.page == Page::Pause) {
            Start();
        } else if (place.page == Page::Main) { // (the way out of the game: no row of its own)
            m_blip = Blip::Choose;
            m_asked = Do::Quit;
            m_stack.push_back({Page::Confirm});
            Came(false);
        }
        return;
    }
    if (place.page == Page::Moves) {
        const int by = buttons & (recomp::kMenuRight | recomp::kMenuDown) ? 1 : buttons & (recomp::kMenuLeft | recomp::kMenuUp) ? -1 : 0;
        const int n = static_cast<int>(std::size(kSoloCharacters));
        if (by) {
            m_blip = Blip::Move;
            m_moves = (m_moves + by + n) % n;
            m_changedAt = m_now;
            m_changedBy = by;
        } else if (buttons & recomp::kMenuConfirm) {
            m_blip = Blip::Back;
            m_stack.pop_back();
            Came(true);
        }
        return;
    }
    const std::vector<Row> rows = Rows(place.page);
    const int n = static_cast<int>(rows.size());
    if (!n) {
        return;
    }
    place.row = std::clamp(place.row, 0, n - 1);
    if (buttons & (recomp::kMenuUp | recomp::kMenuDown)) {
        m_scene = place.page == Page::Main ? m_drawn : std::vector<uint32_t>();
        m_movedAt = m_now;
        m_changedAt = 0;
        m_movedFrom = place.row;
        place.row = (place.row + (buttons & recomp::kMenuDown ? 1 : n - 1)) % n;
        m_blip = Blip::Move;
        return;
    }
    const Row &row = rows[static_cast<size_t>(place.row)];
    const int by = buttons & recomp::kMenuLeft ? -1 : 1;
    if (row.change && buttons & (recomp::kMenuLeft | recomp::kMenuRight | recomp::kMenuConfirm)) {
        m_blip = Blip::Move;
        m_changedAt = m_now;
        m_changedBy = by;
        if (row.act != Do::None) {
            m_pending = row.act;
            m_fadeFrom = 0;
        } else {
            row.change(by);
        }
        return;
    }
    if (!(buttons & recomp::kMenuConfirm)) {
        return;
    }
    if (row.goes) {
        m_blip = Blip::Choose;
        m_stack.push_back({row.page});
        Came(false);
    } else if (row.ask) {
        m_blip = Blip::Choose;
        m_asked = row.act;
        m_stack.push_back({Page::Confirm});
        Came(false);
    } else if (row.act == Do::Close || row.act == Do::Buttons) {
        m_blip = Blip::Choose;
        m_pending = row.act;
        m_fadeFrom = 0;
    } else if (row.act != Do::None) {
        Ask(row.act);
    } else if (place.page == Page::Confirm) {
        m_blip = Blip::Back;
        m_stack.pop_back();
        Came(true);
    }
}

SoloMenu::Do SoloMenu::Step(uint64_t milliseconds) {
    m_now = milliseconds;
    if (!IsOpen()) {
        return Do::None;
    }
    if (m_now - m_lookAt > 400) {
        m_lookAt = m_now;
        LoadLook();
    }
    static const bool still = StillShot() != nullptr; // (the checks' pictures: one for each change, not for the drift)
    if (const int drift = still ? 0 : static_cast<int>(m_now / kDrift); drift != m_drift) {
        m_drift = drift;
        m_dirty = m_dirty || OnTitle();
    }
    if (m_opened) {
        m_opened = false;
        Came(false);
        m_introAt = OnTitle() ? m_now : 0;
    }
    if (!still) { // (drawn again on every pass while something moves)
        const double since = Age(m_movedAt) - kGlintFirst, last = static_cast<double>(m_now - std::max({m_movedAt, m_pageAt, m_changedAt}));
        m_dirty = m_dirty || (OnTitle() && m_stack.back().page == Page::Main) || After(m_stack.back().page) || last < kMoving || Age(m_introAt) < kIntro || (since >= 0 && std::fmod(since, kGlintEvery) < kGlint + 20);
    }
    if (m_pending == Do::None) {
        return Do::None;
    }
    // (an action that leaves the page: once the picture has gone dark)
    const int fade = m_fadeFrom ? static_cast<int>((m_now - m_fadeFrom) / kFadeStepTime) : kFadeSteps;
    if (fade < kFadeSteps) {
        m_dirty = m_dirty || fade != m_fade;
        m_fade = fade;
        return Do::None;
    }
    const Do what = m_pending;
    m_pending = Do::None;
    m_fade = 0;
    m_dirty = true;
    return what;
}

// The page after a match, one picture: the winner at the right, how it went and what now in the panel beside them, what to
// work on in the bar along the foot
void SoloMenu::DrawAfter(uint32_t *pixels, int width, int height) const {
    const Paper p = {pixels, width, height};
    const Place place = m_stack.back();
    const std::vector<Row> rows = Rows(place.page);
    const bool again = place.page == Page::Again, cool = !m_won, shot = StillShot() != nullptr;
    const uint32_t white = Colour("white"), grey = Colour("grey"), dark = Colour("dark"), gold = Colour("gold"), red = Colour("streak_middle"), deep = Colour("streak_low");
    const double age = Age(m_pageAt), clock = shot ? 5000 : static_cast<double>(m_now), open = Eased(age - 120, 280);
    Ground(p, m_drift, false, 1, cool, width * 3 / 4);
    Rush(p, age, true, cool);
    const int in = static_cast<int>(std::lround(110 * (1 - Eased(age, 170))));
    Portrait(p, m_winner, true, in + 9, Colour(cool ? "blue_middle" : "lamp"));
    Portrait(p, m_winner, true, in);
    if (age < 230) {
        Portrait(p, m_winner, true, in, 0xFFFFFFFFu, static_cast<int>(255 * (1 - age / 230)));
    }
    Sparks(p, clock, 45, cool, 255);
    const int foot = height - 46, away = -static_cast<int>(std::lround(width * 0.7 * (1 - open))), glint = static_cast<int>(std::fmod(shot ? 200 : clock, 3600) * 0.45) - 30;
    for (int y = 0; y < foot; y++) {
        const int edge = (width > 450 ? 296 : 250) - static_cast<int>(std::floor(y * 12.0 / 25)) + away;
        p.Fill(0, y, edge, y + 1, dark, 232);
        p.Fill(edge, y, edge + 2, y + 1, gold);
        p.Fill(edge + 2, y, edge + 5, y + 1, red);
        p.Fill(edge - 1, y, edge + 4, y + 1, 0xFFFFFFFFu, std::max(0, 255 - std::abs(y - glint) * 11));
        p.Fill(edge + 5, y, edge + 7, y + 1, deep);
    }
    // How it went
    const std::string head = again ? m_won ? "YOU WIN" : "YOU LOSE" : "CONTINUE?";
    const int wide = WordWidth(head, Face::Huge);
    Streak(p, 16 + wide / 2 + away, wide + 70, 17, 43, m_drift, open, 0, 1, cool && again);
    Gold(p, 16 + away, 14, head, Face::Huge, -1, false, cool && again);
    Small(p, 20 + away, 52, m_result, white);
    // What now: the rows lean with the edge
    const int count = static_cast<int>(rows.size()), chosen = std::clamp(place.row, 0, std::max(0, count - 1)), step = count > 4 ? 19 : 22;
    const double since = Age(m_movedAt) - kGlintFirst, cycle = since >= 0 ? std::fmod(since, kGlintEvery) / kGlint : -1;
    const bool lit = m_pending != Do::None && m_fadeFrom && m_fade / 2 % 2 == 0;
    for (int i = 0; i < count; i++) {
        const Row &row = rows[static_cast<size_t>(i)];
        const bool on = i == chosen;
        const int out = on ? static_cast<int>(std::lround(6 * (m_movedFrom != chosen ? Eased(Age(m_movedAt), 130) : 1))) : 0;
        const int y = (again ? 78 : 92) + i * step, x = 46 - static_cast<int>(std::floor(i * step * 12.0 / 25)) + out - static_cast<int>(std::lround(width * 0.6 * (1 - Eased(age - 220 - i * 50, 240))));
        if (on) {
            Gold(p, x, y, row.label, Face::Bold, cycle <= 1 ? cycle : -1, lit);
        } else {
            Word(p, x, y, row.label, grey);
        }
        if (!row.value.empty()) {
            const int half = row.label == "STYLE" ? 46 : 25, left = x + WordWidth(row.label) + 16, at = left + half + 9; // (half: of the widest of its choices)
            const int push = on && m_changedAt ? static_cast<int>(std::lround(4 * (1 - Eased(Age(m_changedAt), kChange)))) : 0;
            if (on) {
                Arrow(p, left - (m_changedBy < 0 ? push : 0), y, -1, 0, gold);
                Arrow(p, at + half + (m_changedBy > 0 ? push : 0), y, 1, 0, gold);
                MiddleGold(p, at + push * 2 * m_changedBy, y, row.value, Face::Bold, -1, false, true);
            } else {
                Middle(p, at, y, row.value, white);
            }
        }
    }
    // What to work on (nothing to say: what the chosen row does)
    const int up = static_cast<int>(std::lround(46 * (1 - Eased(age - 60, 240))));
    p.Fill(0, foot + up, width, height, dark);
    p.Fill(0, foot + up, width, foot + up + 1, red);
    const std::string words = again && g_solo.sparringWords ? g_solo.sparringWords() : "";
    if (const size_t end = words.find('\n'); end != std::string::npos) {
        Word(p, 14, foot + 9 + up, words.substr(0, end), gold);
        Small(p, 14, foot + 28 + up, words.substr(end + 1), white);
    } else if (count) {
        Small(p, 14, foot + 18 + up, rows[static_cast<size_t>(chosen)].help, white);
    }
}

void SoloMenu::Draw(uint32_t *pixels, int width, int height) const {
    const Paper p = {pixels, width, height};
    if (!IsOpen()) {
        return;
    }
    const Place place = m_stack.back();
    const uint32_t white = Colour("white"), grey = Colour("grey"), dark = Colour("dark"), gold = Colour("gold");
    const int middle = width / 2;
    const size_t dots = static_cast<size_t>(width) * height;
    if (After(place.page)) {
        DrawAfter(pixels, width, height);
        m_drawn.assign(pixels, pixels + dots);
        if (m_fade) {
            p.Fill(0, 0, width, height, 0xFF000000u, 255 * m_fade / (kFadeSteps - 1));
        }
        return;
    }
    if (OnTitle() && place.page == Page::Main) {
        const bool first = m_stack.size() == 1 && Age(m_introAt) < kIntro;
        Scene(p, place.row, m_mine, m_drift, Eased(Age(m_introAt), 600), first ? Age(m_introAt) - 330 : 100000, StillShot() ? 5000 : static_cast<double>(m_now), m_pending != Do::None && m_fadeFrom && m_fade / 2 % 2 == 0);
        if (const double fade = Eased(Age(m_movedAt), 240); fade < 1 && m_scene.size() == dots) { // (from one row's people to the next's)
            for (int y = 0; y < height; y++) {
                for (int x = std::max(0, SideEdge(y)); x < width; x++) {
                    p.Blend(x, y, m_scene[static_cast<size_t>(y) * width + x], static_cast<int>(255 * (1 - fade)));
                }
            }
        }
        Side(p, first ? static_cast<int>(std::lround(-p.w * 0.6 * (1 - Eased(Age(m_introAt), 380)))) : 0, StillShot() ? 200 : static_cast<double>(m_now));
    } else if (OnTitle()) {
        Ground(p, m_drift, true, Eased(Age(m_introAt), 600));
    } else {
        p.Fill(0, 0, width, height, dark, static_cast<int>(Look("dim") * ((m_stack.size() == 1 && !m_sweeps) || m_direct ? Eased(Age(m_pageAt), kDim) : 1))); // (the fight dims as the menu opens)
    }
    if (place.page == Page::Moves) {
        const SoloCharacter &who = kSoloCharacters[m_moves];
        p.Fill(0, 0, width, height, dark, Look("panel_dim"));
        const int left = middle - Look("moves_wide") / 2 + 14, name = WordWidth(who.name, Face::Large) / 2 + 34;
        Title(p, middle, who.name, Eased(Age(m_pageAt) - 40, 260), m_drift);
        const int push = static_cast<int>(std::lround(4 * (1 - Eased(Age(m_changedAt), kChange)))); // (the arrow pressed jumps outward)
        Arrow(p, middle - name - 9 - (m_changedBy < 0 ? push : 0), Look("title_y") + 3, -1, 0, gold);
        Arrow(p, middle + name + (m_changedBy > 0 ? push : 0), Look("title_y") + 3, 1, 0, gold);
        int y = 42;
        const int input = left + 160;
        const auto line = [&](const SoloMove &move, uint32_t colour, const char *number) {
            Small(p, left - 14, y + 1, number, gold);
            Small(p, left, y + 1, move.name, colour);
            Input(p, input, y, move.input);
            y += 13;
        };
        Word(p, left - 14, y, "SUPER ARTS", gold);
        y += 14;
        static constexpr const char *kNumbers[3] = {"1", "2", "3"};
        for (int i = 0; i < 3; i++) {
            if (who.supers[i].name) {
                line(who.supers[i], white, kNumbers[i]);
            }
        }
        y += 4;
        Word(p, left - 14, y, "SPECIAL MOVES", gold);
        y += 14;
        for (const SoloMove &move : who.moves) {
            if (move.name && *move.name) {
                line(move, white, "");
            }
        }
        Middle(p, middle, Look("hint_y") - 6, "Shown facing right: turn left and right around when you face left.", grey, Face::Small);
        Middle(p, middle, Look("hint_y") + 5, "P: any punch   K: any kick", grey, Face::Small);
    } else {
        const bool main = place.page == Page::Main;
        const std::vector<Row> rows = Rows(place.page);
        const bool values = std::any_of(rows.begin(), rows.end(), [](const Row &r) { return !r.value.empty(); });
        const int step = Look(main ? "main_row_step" : "row_step"), count = static_cast<int>(rows.size());
        const Face face = main ? Face::Large : Face::Bold;
        const int tall = Tall(face);
        int widest = 0, widestValue = 0;
        for (const Row &row : rows) {
            widest = std::max(widest, WordWidth(row.label, face));
            widestValue = std::max(widestValue, row.level >= 0 ? kSlider + 34 : WordWidth(row.value, face));
        }
        // With values: names from a left edge, values about a middle of their own with the arrows at fixed places beside
        // them, the whole about the picture's middle
        const int valueWide = widestValue + 44, gap = 22, block = widest + gap + valueWide;
        const int nameX = middle - block / 2, valueX = nameX + widest + gap + valueWide / 2;
        int y = main ? std::max(Look("main_rows_y"), Look("logo_y") + kLogoHeight + 7) : Look("rows_y");
        if (main) {
            DrawLogo(p, Look("logo_x"), Look("logo_y"), Age(m_introAt));
        } else {
            Title(p, middle, place.page == Page::Confirm && m_asked == Do::Quit ? "CLOSE THE GAME?" : PageName(place.page), Eased(Age(m_pageAt) - 40, 260), m_drift);
            y += std::max(0, (Look("help_y") - 4 - y - count * step) / 2);
        }
        const int under = std::min(Look("logo_x") + LogoMiddle(), 104); // (the main menu: the middle of its column; a wider logo leaves it clear of the edge)
        const int chosen = std::clamp(place.row, 0, std::max(0, count - 1));
        // The chosen row's words: light for a moment as they are come to and when they are chosen, a glint across them now and then
        const double since = Age(m_movedAt) - kGlintFirst, cycle = since >= 0 ? std::fmod(since, kGlintEvery) / kGlint : -1;
        const double glint = cycle <= 1 ? cycle : -1;
        const bool lit = m_pending != Do::None && m_fadeFrom && m_fade / 2 % 2 == 0;
        if (main && count) { // (the streak: painted on where the choice has come to, as the one it left dries off the same way)
            const int from = std::clamp(m_movedFrom, 0, count - 1), way = chosen > from ? 1 : chosen < from ? -1 : 1;
            const auto stroke = [&](int row, double painted, double gone) {
                const int at = y + row * step;
                const int wide = WordWidth(rows[static_cast<size_t>(row)].label, face);
                Streak(p, under, wide * 5 / 4 + 60, at - 2, at + tall + 2, m_drift, painted, gone, way);
            };
            if (const double gone = Age(m_movedAt) / kDry; from != chosen && gone < 1) {
                stroke(from, 1, gone);
            }
            stroke(chosen, m_stack.size() == 1 && Age(m_introAt) < kIntro ? Eased(Age(m_introAt) - 620, 300) : from != chosen ? Eased(Age(m_movedAt), kPaint) : 1, 0);
        }
        const auto mainX = [&](int row) {
            return StartAbout(under, rows[static_cast<size_t>(row)].label, face);
        };
        const double changed = Eased(Age(m_changedAt), kChange);
        for (int i = 0; i < count; i++, y += step) {
            const Row &row = rows[static_cast<size_t>(i)];
            const bool on = i == chosen;
            const bool fixed = !row.value.empty() && !row.change;
            // (a page's rows come in one after another: from the right going in, from the left going back)
            const int come = main && Age(m_introAt) < kIntro ? static_cast<int>(std::lround(width * 0.75 * (1 - Eased(Age(m_introAt) - 480 - i * 70, 260))))
                                                             : static_cast<int>(std::lround((m_pageBack ? -18 : 18) * (1 - Eased(Age(m_pageAt) - i * kNext, kCome))));
            if (main) {
                if (on) {
                    Gold(p, mainX(i) - come, y, row.label, face, glint, lit);
                } else {
                    Word(p, mainX(i) - come, y, row.label, Darker(grey, 150), face);
                }
                continue;
            }
            if (!values) {
                if (on) {
                    MiddleGold(p, middle + come, y, row.label, face, glint, lit);
                } else {
                    Middle(p, middle + come, y, row.label, grey, face);
                }
                continue;
            }
            if (on) {
                Gold(p, nameX + come, y, row.label, face, glint, lit);
            } else {
                Word(p, nameX + come, y, row.label, grey, face);
            }
            if (row.level >= 0) {
                const int x = valueX + come - valueWide / 2 + 9;
                Slider(p, x, y + (tall - 7) / 2, row.level, on);
                Small(p, x + kSlider + 12, y + (tall - 7) / 2, row.value, on ? white : grey);
            } else if (!row.value.empty()) {
                const bool now = i == chosen && m_changedAt;
                const int push = now ? static_cast<int>(std::lround(4 * (1 - changed))) : 0;
                if (on && !fixed) {
                    Arrow(p, valueX + come - valueWide / 2 - (m_changedBy < 0 ? push : 0), y, -1, 0, gold);
                    Arrow(p, valueX + come + valueWide / 2 - 9 + (m_changedBy > 0 ? push : 0), y, 1, 0, gold);
                }
                if (on && !fixed) {
                    MiddleGold(p, valueX + come + push * 2 * m_changedBy, y, row.value, face, -1, false, true);
                } else {
                    Middle(p, valueX + come, y, row.value, fixed ? grey : white, face);
                }
            }
        }
        if (main && count) {
            Small(p, 14, Look("main_help_y"), rows[static_cast<size_t>(chosen)].help, white);
            if (chosen == 1 && !m_last.empty()) {
                Small(p, width - 14 - SmallWidth(m_last), Look("main_help_y"), m_last, gold);
            }
        }
        if (values && count) { // (what a setting does; the plain lists speak for themselves)
            Middle(p, middle, Look("help_y"), rows[static_cast<size_t>(chosen)].help, white, Face::Small);
        }
    }
    if (m_sweeps && m_before.size() == dots && Age(m_pageAt) < kTurn) { // (a page over the one before)
        Dissolve(p, Age(m_pageAt) / kTurn, m_before.data());
    }
    m_drawn.assign(pixels, pixels + dots);
    if (m_fade && !OnTitle()) {
        p.Fill(0, 0, width, height, 0xFF000000u, 255 * m_fade / (kFadeSteps - 1));
    } else if (m_fade) {
        Dissolve(p, static_cast<double>(m_fade) / (kFadeSteps - 1), nullptr);
    }
}

// ---- Character select (runtime/game.h, SoloSelect): the game draws its portraits and faces between these ----
namespace {
const SoloCharacter *Fighter(const char *key) {
    for (const SoloCharacter &c : kSoloCharacters) {
        if (!strcmp(c.key, key)) {
            return &c;
        }
    }
    return nullptr;
}
void SelectGround(const cps3recomp::SoloSelect &view, uint32_t *pixels, int width, int height) {
    const Paper p = {pixels, width, height};
    if (view.winner >= 0) { // (as the page after a match has it)
        Ground(p, view.age / 5, false, 1, view.winner == 1, width * 3 / 4);
        return;
    }
    Ground(p, view.age / 5, false);
}
// The faces' band: from the top to the bottom, leaning as their rows do
constexpr double kBandLean = 12.0 / 25;
void SelectBand(const cps3recomp::SoloSelect &view, uint32_t *pixels, int width, int height) {
    const Paper p = {pixels, width, height};
    const uint32_t dark = Colour("dark"), gold = Colour("gold"), red = Colour("streak_middle"), deep = Colour("streak_low");
    for (int y = view.two ? 172 : 190; y < height; y++) { // (under the small text; with two, over the foot of the first portrait, which the game cuts off)
        p.Fill(0, y, width, y + 1, dark, view.two ? std::min(255, (y - 171) * 8) : std::min(150, (y - 189) * 22));
    }
    for (int y = view.band ? 0 : height; y < height; y++) {
        const int left = view.left - 9 + static_cast<int>(std::floor((154 - y) * kBandLean)), right = left + 129;
        p.Fill(left, y, right, y + 1, dark, 225);
        p.Fill(left - 6, y, left - 4, y + 1, deep);
        p.Fill(left - 4, y, left - 1, y + 1, red);
        p.Fill(left - 1, y, left + 1, y + 1, gold);
        p.Fill(right - 1, y, right + 1, y + 1, gold);
        p.Fill(right + 1, y, right + 4, y + 1, red);
        p.Fill(right + 4, y, right + 6, y + 1, deep);
    }
}
// Text in the small lettering, broken into lines no wider than `wide`
void Lines(const Paper &p, int x, int y, int wide, const std::string &text, uint32_t colour) {
    std::string line;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at), longer = line.empty() ? word : line + " " + word;
        if (SmallWidth(longer) > wide && !line.empty()) {
            Small(p, x, y, line, colour);
            y += 10;
            line = word;
        } else {
            line = longer;
        }
        at = end + 1;
    }
    Small(p, x, y, line, colour);
}
// What a newcomer is told while picking; always on, never in a fight
const SoloHelp *Help(const char *key) {
    for (const SoloHelp &help : kSoloHelp) {
        if (!strcmp(help.key, key)) {
            return &help;
        }
    }
    return nullptr;
}
constexpr const char *kLevels[3] = {"EASY", "MEDIUM", "HARD"};
uint32_t LevelColour(int level) {
    return Colour(level == 0 ? "easy" : level == 1 ? "medium" : "hard");
}
void SelectWords(const cps3recomp::SoloSelect &view, uint32_t *pixels, int width, int height) {
    const Paper p = {pixels, width, height};
    const uint32_t white = Colour("white"), grey = Colour("grey"), dark = Colour("dark"), gold = Colour("gold");
    const auto lean = [](int y) { return static_cast<int>(std::floor((154 - y) * kBandLean)); };
    if (view.winner >= 0) { // (the winner's screen: the name and, under it, what they say)
        const int n = view.winner;
        const SoloCharacter *who = Fighter(view.side[n].key);
        const std::string name = who ? who->name : "Gill";
        const double come = Eased(view.age - 24, 14);
        const int wide = WordWidth(name, Face::Huge), y = 128, by = static_cast<int>(std::lround(-26 * (1 - come)));
        Streak(p, 22 + wide / 2, wide + 96, y + 3, y + 29, view.age / 5, come, 0, 1, n == 1);
        if (come > 0) {
            Word(p, 24 + by, y - 11, "WINNER", white);
            Gold(p, 22 + by, y, name, Face::Huge, -1, false, n == 1);
        }
        const int foot = height - static_cast<int>(std::lround(48 * come));
        p.Fill(0, foot, width, height, dark, 225);
        p.Fill(0, foot, width, foot + 1, n ? Colour("blue_middle") : gold, 255);
        return;
    }
    const bool arts = view.side[0].state == 3 || view.side[0].state == 4 || view.side[1].state == 3 || view.side[1].state == 4;
    for (int n = 0; n < 2; n++) {
        const auto &side = view.side[n];
        const SoloCharacter *who = side.state >= 2 ? Fighter(side.key) : nullptr;
        static constexpr SoloCharacter kGill = {"gill", "Gill", "", {}, {}}; // (the boss: not one to choose)
        who = !who && side.state >= 2 && !strcmp(side.key, "gill") ? &kGill : who;
        if (!who) {
            continue;
        }
        const bool art = side.state >= 3;
        const std::string name = who->name;
        const int wide = WordWidth(name, Face::Huge), y = view.two ? 176 : 160;
        const double come = art && side.state < 5 ? 1 : Eased(side.since, 10);
        const int x = n ? width - 18 - wide : 18, by = static_cast<int>(std::lround((n ? 26 : -26) * (1 - come)));
        Streak(p, x + wide / 2, wide + 96, y + 3, y + 29, view.age / 5, come, 0, n ? -1 : 1, n == 1);
        Gold(p, x + by, y, name, Face::Huge, -1, false, n == 1);
        const SoloHelp *help = side.state >= 2 && side.state < 5 && !view.versus && (n == 0 || view.side[0].state >= 5) ? Help(side.key) : nullptr; // (only whose turn it is to be picked)
        const bool levels = n == 0 || !cps3recomp::g_solo.sparringOn(); // (hard to play, not hard to beat: not said of an opponent)
        if (help && side.state == 2) { // (what to expect of them, for whoever does not know)
            const char *level = kLevels[help->level];
            if (levels) {
                Word(p, n ? width - 20 - WordWidth(level) : 20 + by, y - 16, level, LevelColour(help->level));
            }
            if (view.two) {
                Small(p, n ? width - 16 - SmallWidth(help->line) : 16, y + 36, help->line, white);
            } else {
                Lines(p, 16, y + 37, view.left - 9 + lean(210) - 30, help->line, white);
            }
        }
        if (const char *super = who->supers[side.art].name; view.versus && super) {
            Word(p, n ? width - 20 - WordWidth(super) : 20, y + 32, super, white);
        }
        if (side.state != 3 && side.state != 4) {
            continue;
        }
        // The super arts, named in English, with how each is done
        const double open = Eased(view.artAge, 14);
        int plate = 232;
        for (const SoloMove &super : who->supers) {
            plate = std::max(plate, 60 + WordWidth(super.name ? super.name : ""));
            if (help && levels) { // (room for the word after the input)
                plate = std::max(plate, 40 + Input({nullptr, 0, 0}, 0, 0, super.input ? super.input : "") + SmallWidth("NOT RECOMMENDED") + 14);
            }
        }
        const int left = std::min(view.two ? n ? 96 : 176 : 262, width - 18 - plate) + static_cast<int>(std::lround((1 - open) * 240));
        for (int i = 0; i < 3; i++) {
            const bool on = i == side.art;
            const int top = 48 + i * 37, from = left - i * 9;
            for (int line = 0; line < 32; line++) {
                const int shift = static_cast<int>((31 - line) * 0.3);
                p.Fill(from + shift, top + line, from + plate + shift, top + line + 1, on ? Colour(line < 6 ? "streak_light" : line < 19 ? "streak_middle" : "streak_low") : dark, on ? 255 : 205);
                p.Fill(from + shift - 2, top + line, from + shift, top + line + 1, on ? gold : Colour("streak_low"));
            }
            const std::string number(1, static_cast<char>('1' + i));
            if (on) {
                Gold(p, from + 18, top + 8, number, Face::Large, -1, false);
                Gold(p, from + 42, top + 4, who->supers[i].name ? who->supers[i].name : "", Face::Bold, -1, false);
            } else {
                Word(p, from + 18, top + 8, number, grey, Face::Large);
                Word(p, from + 42, top + 4, who->supers[i].name ? who->supers[i].name : "", grey);
            }
            Input(p, from + 40, top + 19, who->supers[i].input ? who->supers[i].input : "");
            if (help && levels) {
                static constexpr const char *kAdvised[3] = {"NOT RECOMMENDED", "SOMETIMES", "RECOMMENDED"};
                const int advised = help->advised[i];
                const std::string level = kAdvised[advised];
                Small(p, from + plate - 4 - SmallWidth(level), top + 21, level, Colour(advised == 2 ? "easy" : on ? "white" : advised ? "medium" : "hard"));
            }
        }
        if (help) {
            const char *line = help->supers[side.art];
            if (view.two) {
                Small(p, n ? width - 16 - SmallWidth(line) : 16, y + 36, line, white);
            } else {
                Lines(p, 16, y + 37, 240, line, white);
            }
        }
    }
    // What to do now
    const bool partner = view.two && view.side[0].state >= 5;
    const std::string first = "CHOOSE YOUR", second = arts ? "SUPER ART" : "FIGHTER";
    if (view.two && (view.side[0].state < 5 || view.side[1].state < 5)) {
        Middle(p, width / 2, 4, partner ? arts ? cps3recomp::g_solo.sparringOn() ? "THE OPPONENT'S SUPER ART" : "THE PARTNER'S SUPER ART" : cps3recomp::g_solo.sparringOn() ? "CHOOSE AN OPPONENT" : "CHOOSE A PARTNER" : arts ? "CHOOSE YOUR SUPER ART" : "CHOOSE YOUR FIGHTER", white);
    } else if (!view.two && view.side[0].state >= 2 && view.side[0].state < 5) {
        Word(p, width - 16 - WordWidth(first), 176, first, grey);
        Word(p, width - 20 - WordWidth(second, Face::Large), 189, second, white, Face::Large);
    }
}
// All of character select but the versus screen: whoever is chosen from stands large on one side, the player on the left in red, a partner
// or an opponent on the right in blue, all of it the other way round (user, 2026-12-26); on the other side, over a dark leaning panel, the grid of fighters and then the super arts
bool SelectScreen(const cps3recomp::SoloSelect &view, uint32_t *pixels, int width, int height) {
    using cps3recomp::kSoloColumns, cps3recomp::kSoloRows, cps3recomp::kSoloGrid;
    if (Portraits().empty()) {
        return false;
    }
    const Paper p = {pixels, width, height};
    static int seen = 0, turn = 0, turnAt = 0, artsAt = 0;
    static bool arts = false;
    if (view.age < seen || view.age - seen > 30) {
        turn = turnAt = artsAt = 0, arts = false;
    }
    seen = view.age;
    if (const int now = view.two && view.side[0].state >= 5 ? 1 : 0; now != turn) {
        turn = now, turnAt = view.age, arts = false;
    }
    const auto &side = view.side[turn];
    if (const bool now = side.state >= 3; now != arts) {
        arts = now, artsAt = view.age;
    }
    const bool cool = turn == 1;
    const uint32_t white = Colour("white"), grey = Colour("grey"), dark = Colour("dark"), gold = Colour("gold"), rim = cool ? 0xFFDCD0C4u : gold;
    const uint32_t light = Colour(cool ? "blue_light" : "streak_light"), middle = Colour(cool ? "blue_middle" : "streak_middle"), low = Colour(cool ? "blue_low" : "streak_low");
    constexpr double kFrame = 1000 / 60.0;
    const double clock = view.age * kFrame, since = (view.age - turnAt) * kFrame, artAge = (view.age - artsAt) * kFrame, open = Eased(since, 260);
    const SoloCharacter *who = side.state >= 2 && !side.random ? Fighter(side.key) : nullptr;

    // The fighter
    Ground(p, view.age / 5, false, 1, cool, cool ? width * 3 / 4 : width / 4);
    const double came = arts ? 1000 : std::min(side.since * kFrame, since);
    if (who) {
        Rush(p, came, cool, cool);
        const int in = static_cast<int>(std::lround(110 * (1 - Eased(came, 150)))) * (cool ? 1 : -1);
        Portrait(p, who->key, cool, in + 9, middle);
        Portrait(p, who->key, cool, in);
        const double lit = arts ? artAge : came;
        if (lit < 200) {
            Portrait(p, who->key, cool, in, 0xFFFFFFFFu, static_cast<int>((arts ? 170 : 70) * (1 - lit / 200)));
        }
    }
    Sparks(p, clock, 40, cool, 255);
    for (int y = 150; y < height; y++) {
        p.Fill(0, y, width, y + 1, dark, std::min(150, (y - 149) * 5));
    }

    // The panel
    const double wider = arts ? (cool ? 64 : 26) * Eased(artAge, 200) : 0; // (64: just clear of the cards)
    constexpr int kTop = 32, kStep = 41, kWide = 45, kTall = 37;
    const auto lean = [](int y) { return static_cast<int>(std::floor((kTop - y) * kBandLean)); };
    const int away = static_cast<int>(std::lround((1 - open) * width * 0.65)) * (cool ? -1 : 1);
    const int rowsLeft = cool ? 15 : width - 12 - kSoloColumns * kWide; // (the first row's left end; each next one is further from the picture's side)
    const auto edge = [&](int y) { return (cool ? 20 + kSoloColumns * kWide + static_cast<int>(wider) - lean(y) : rowsLeft - 8 - static_cast<int>(wider) + lean(y)) + away; };
    const int foot = 203, glint = static_cast<int>(std::fmod(clock, 3600) * 0.45) - 30;
    for (int y = 0; y < foot; y++) {
        const int x = edge(y), way = cool ? 1 : -1;
        cool ? p.Fill(0, y, x, y + 1, dark, 228) : p.Fill(x, y, width, y + 1, dark, 228);
        const auto line = [&](int from, int wide, uint32_t colour, int alpha = 255) {
            cool ? p.Fill(x + from, y, x + from + wide, y + 1, colour, alpha) : p.Fill(x - from - wide, y, x - from, y + 1, colour, alpha);
        };
        (void)way;
        line(0, 2, rim);
        line(2, 3, middle);
        line(5, 2, low);
        line(-1, 5, 0xFFFFFFFFu, std::max(0, 255 - std::abs(y - glint) * 11));
    }
    const bool sparring = cps3recomp::g_solo.sparringOn();
    const std::string title = !cool ? arts ? "CHOOSE YOUR SUPER ART" : "CHOOSE YOUR FIGHTER" : arts ? sparring ? "THEIR SUPER ART" : "PARTNER'S SUPER ART" : sparring ? "CHOOSE YOUR OPPONENT" : "CHOOSE A PARTNER";
    Word(p, cool ? 14 - static_cast<int>((1 - open) * width) : width - 14 - WordWidth(title) + static_cast<int>((1 - open) * width), 11, title, white);

    const auto face = [&](const std::string &key, int x, int y, int alpha) {
        for (const Portrayed &f : Portraits()) {
            if (f.key != key) {
                continue;
            }
            int left = 36, right = -1, top = 27, bottom = -1; // (what there is of it goes in the middle)
            for (int i = 0; i < 36 * 27; i++) {
                if (f.face[static_cast<size_t>(i)] >> 24) {
                    left = std::min(left, i % 36), right = std::max(right, i % 36), top = std::min(top, i / 36), bottom = std::max(bottom, i / 36);
                }
            }
            const int dx = static_cast<int>(std::floor((35 - left - right) / 2.0)), dy = static_cast<int>(std::floor((26 - top - bottom) / 2.0));
            for (int i = 0; i < 36 * 27; i++) {
                if (f.face[static_cast<size_t>(i)] >> 24) {
                    p.Blend(x + dx + i % 36, y + dy + i / 36, f.face[static_cast<size_t>(i)], alpha);
                }
            }
        }
    };
    const auto plate = [&](int x, int y, int wide, int tall, bool on, uint32_t round) {
        for (int line = 0; line < tall; line++) {
            const int from = x + static_cast<int>((cool ? line : tall - 1 - line) * kBandLean), end = line == 0 || line == tall - 1;
            p.Fill(from, y + line, from + wide, y + line + 1, end ? round : on ? line < tall / 5 ? light : line < tall * 3 / 5 ? middle : low : 0xFF120A1Cu);
            p.Fill(from, y + line, from + (on ? 2 : 1), y + line + 1, round);
            p.Fill(from + wide - (on ? 2 : 1), y + line, from + wide, y + line + 1, round);
        }
    };
    const SoloHelp *help = who && side.state < 5 ? Help(side.key) : nullptr;
    std::string words;
    if (!arts) {
        for (int i = 0; i < kSoloRows * kSoloColumns; i++) {
            const int row = i / kSoloColumns, column = i % kSoloColumns;
            const std::string key = kSoloGrid[row][column];
            const bool on = side.state >= 2 && (side.random ? key.empty() : key == side.key), taken = cool && !key.empty() && key == view.side[0].key;
            const int late = static_cast<int>(std::lround((1 - Eased(since - 60 - (row + column) * 22, 200)) * width * 0.6)) * (cool ? -1 : 1);
            const int x = rowsLeft + row * (cool ? 20 : -20) + column * kWide + late, y = kTop + row * kStep;
            const int up = on ? static_cast<int>(std::lround(3 * (1 - Eased(came, 120)))) : 0; // (it jumps as it is come to)
            plate(x - 8, y - up, kWide - 4, kTall, on, on ? rim : taken ? Colour("streak_light") : 0xFF3A2430u);
            if (key.empty()) {
                Word(p, x + 10, y + 10 - up, "?", on ? white : grey, Face::Large);
            } else {
                face(key, x + 3, y + 5 - up, 255);
            }
        }
        words = side.random ? "Can't decide? The game picks someone for you." : help ? help->line : "";
    } else if (who) {
        for (int i = 0; i < 3; i++) {
            const SoloMove &super = who->supers[i];
            const bool on = i == side.art;
            const int tall = 47, y = kTop + i * 54, wide = 282;
            const int late = static_cast<int>(std::lround((1 - Eased(artAge - i * 50, 220)) * width * 0.7)) * (cool ? -1 : 1);
            const int x = (cool ? 14 + i * 26 : width - 14 - wide - 22 - i * 26) + late + (on ? cool ? 5 : -5 : 0);
            plate(x, y, wide, tall, on, on ? rim : 0xFF3A2430u);
            const std::string number(1, static_cast<char>('1' + i)), name = super.name ? super.name : "";
            if (on) {
                Gold(p, x + 26, y + 15, number, Face::Large, -1, false, cool);
                Gold(p, x + 52, y + 8, name, Face::Bold, -1, false, cool);
            } else {
                Word(p, x + 26, y + 15, number, grey, Face::Large);
                Word(p, x + 52, y + 8, name, grey);
            }
            Input(p, x + 46, y + 27, super.input ? super.input : "");
            if (const SoloHelp *its = Help(side.key); its) {
                static constexpr const char *kAdvised[3] = {"NOT RECOMMENDED", "SOMETIMES", "RECOMMENDED"};
                const int advised = its->advised[i];
                const std::string level = kAdvised[advised];
                Small(p, x + wide - 12 - SmallWidth(level), y + 30, level, on ? white : Colour(advised == 2 ? "easy" : advised ? "medium" : "hard"));
            }
        }
        words = help ? help->supers[side.art] : "";
    }

    // Who it is
    if (const std::string name = who ? who->name : side.random ? "RANDOM" : ""; !name.empty()) {
        const Face large = arts ? Face::Large : Face::Huge; // (the cards want the room)
        const int wide = WordWidth(name, large), y = arts ? 178 : 166, x = cool ? width - 16 - wide : 16;
        const double in = arts ? 1 : Eased(came, 170);
        const int by = static_cast<int>(std::lround((cool ? 40 : -40) * (1 - in)));
        Streak(p, x + wide / 2, wide + 80, y + (arts ? -1 : 3), y + (arts ? 17 : 29), view.age / 5, in, 0, cool ? -1 : 1, cool);
        Gold(p, x + by, y, name, large, -1, false, cool);
        if (const SoloHelp *its = who ? Help(side.key) : nullptr; its) {
            const std::string level = kLevels[its->level];
            Word(p, cool ? width - 18 - WordWidth(level) : 18 + by, y - 14, level, LevelColour(its->level));
        }
    }
    // The bar along the foot, as in the main menu
    p.Fill(0, foot, width, height, dark);
    p.Fill(0, foot, width, foot + 1, middle);
    Small(p, 14, foot + 7, words, white);
    if (const std::string hint = "Punch: choose   Kick: back"; 14 + SmallWidth(words) + 20 + SmallWidth(hint) + 14 < width) {
        Small(p, width - 14 - SmallWidth(hint), foot + 7, hint, grey);
    }
    return true;
}
} // namespace
static const bool g_selectReady = [] {
    g_solo.selectScreen = SelectScreen;
    g_solo.selectGround = SelectGround;
    g_solo.versusFighters = [](const cps3recomp::SoloSelect &view, uint32_t *pixels, int width, int height) {
        for (const auto &side : view.side) {
            const auto &all = Portraits();
            if (std::none_of(all.begin(), all.end(), [&](const Portrayed &one) { return one.key == side.key; })) {
                return false;
            }
        }
        const Paper p = {pixels, width, height};
        for (int n = pixels ? 1 : -1; n >= 0; n--) { // (the player in front)
            Portrait(p, view.side[n].key, n == 1, n ? 9 : -9, Colour(n ? "blue_middle" : "lamp")); // (each one's shadow away from the other: user)
            Portrait(p, view.side[n].key, n == 1, 0);
        }
        return true;
    };
    g_solo.selectBand = SelectBand;
    g_solo.selectWords = SelectWords;
    return true;
}();

void SoloMenu::DrawSetup(uint32_t *pixels, int width, int height, const recomp::sdl::ButtonSetup::View &view) const {
    using Place = recomp::sdl::PanelPlace;
    using Lit = recomp::sdl::ButtonSetup::View::Lit;
    const Paper p = {pixels, width, height};
    const uint32_t white = Colour("white"), grey = Colour("grey"), dark = Colour("dark"), gold = Colour("gold"), punch = Colour("punch"), kick = Colour("kick"), lamp = Colour("lamp");
    const int middle = width / 2, top = 84;
    if (OnTitle()) {
        Ground(p, m_drift, true);
    } else {
        p.Fill(0, 0, width, height, dark, 225);
    }
    Title(p, middle, "SET BUTTONS", 1, m_drift);
    if (view.picking) {
        Middle(p, middle, 52, "PRESS ANY BUTTON TO BEGIN", gold);
    } else if (view.trying) {
        Middle(p, middle, 52, "TRY THEM: WHAT YOU PRESS LIGHTS UP", gold);
    } else {
        Middle(p, middle, 44, "Press the button for", grey, Face::Small);
        Middle(p, middle, 56, view.ask, gold);
    }
    // The panel: the directions as four arrows, punches over kicks, Coin and Start under them
    const auto round = [&](int cx, int cy, int radius, uint32_t colour) {
        for (int y = -radius; y <= radius; y++) {
            const int half = static_cast<int>(std::lround(std::sqrt((radius + 0.3) * (radius + 0.3) - y * y)));
            p.Fill(cx - half, cy + y, cx + half + 1, cy + y + 1, colour);
        }
    };
    for (const auto &key : view.keys) {
        const bool lit = key.lit == Lit::Asked || key.lit == Lit::Held;
        const uint32_t edge = lit ? white : key.lit == Lit::Set ? gold : Darker(grey, 110);
        if (key.place == Place::Button) {
            const int cx = middle + 24 + key.slot % 3 * 34 + (key.slot % 3 ? 2 : 0), cy = top + 16 + key.slot / 3 * 34 - (key.slot % 3 ? 4 : 0);
            const uint32_t own = key.slot < 3 ? punch : kick;
            round(cx + 1, cy + 2, 14, dark);
            round(cx, cy, 14, edge);
            round(cx, cy, 12, lit ? own : Darker(own, key.lit == Lit::Waiting ? 80 : 176));
            if (lit) { // (a light along its top)
                p.Fill(cx - 5, cy - 10, cx + 6, cy - 9, white, 170);
            }
            Word(p, cx - WordWidth(key.label) / 2 - 1, cy - 5, key.label, key.lit == Lit::Waiting ? Darker(grey, 150) : white);
        } else if (key.place == Place::Start || key.place == Place::Coin) {
            const bool start = key.place == Place::Start;
            const std::string word = start ? "START" : "COIN";
            const int x = middle + (start ? 4 : -74), y = 163;
            p.Band(x, y, x + 62, y + 16, edge);
            p.Band(x + 2, y + 1, x + 61, y + 15, lit ? lamp : dark);
            Word(p, x + 34 - WordWidth(word) / 2, y + 3, word, key.lit == Lit::Waiting ? Darker(grey, 150) : white);
        } else {
            const int dx = key.place == Place::Left ? -1 : key.place == Place::Right ? 1 : 0, dy = key.place == Place::Up ? -1 : key.place == Place::Down ? 1 : 0;
            const int x = middle - 82 + dx * 24, y = top + 30 + dy * 24;
            p.Fill(x - 10, y - 10, x + 11, y + 11, edge);
            p.Fill(x - 9, y - 9, x + 10, y + 10, lit ? lamp : dark);
            Arrow(p, x - 4, y - 4, dx, dy, key.lit == Lit::Waiting ? Darker(grey, 150) : key.lit == Lit::Set ? gold : white);
        }
    }
    if (!view.note.empty()) {
        Middle(p, middle, Look("help_y"), view.note, white, Face::Small);
    } else if (view.trying) {
        Middle(p, middle, Look("help_y"), "All good? START keeps them. COIN (Select) sets them again.", white, Face::Small);
    } else if (!view.picking) {
        Middle(p, middle, Look("help_y"), "To leave one as it is, press a button you have already set.", white, Face::Small);
    }
    Middle(p, middle, Look("hint_y"), "START and SELECT together: leave, nothing changed", grey, Face::Small);
}

std::vector<int16_t> SoloMenu::Sound(Blip blip, const uint8_t *samples, size_t size) {
    // The game's own two sounds of its character select, read from the player's game as they are asked for: moving on the
    // faces (its sound 97) and choosing one (99), where they are in the sound chip's samples (measured 2026-12-25), here at
    // other pitches and quieter. The pitch: 1280/4096 is as the game plays them
    struct Clip {
        uint32_t start, end;
        double pitch, volume;
    };
    static constexpr uint32_t kMove[2] = {0x20FC8A, 0x211824}, kChoose[2] = {0x211826, 0x212B8C};
    const Clip clip = blip == Blip::Move     ? Clip{kMove[0], kMove[1], 1.19, 0.12}
                      : blip == Blip::Choose ? Clip{kChoose[0], kChoose[1], 1.12, 0.20}
                                             : Clip{kChoose[0], kChoose[1], 0.75, 0.16};
    std::vector<int16_t> out;
    if (blip == Blip::None || !samples || clip.end > size) {
        return out;
    }
    std::vector<double> dry;
    const double step = clip.pitch * 1280 / 4096, length = clip.end - clip.start;
    for (double at = 0; at + 1 < length; at += step) {
        const uint32_t place = clip.start + static_cast<uint32_t>(at);
        const auto one = [&](uint32_t n) { return static_cast<double>(static_cast<int8_t>(samples[n ^ 1])); }; // (each pair's bytes swapped)
        const double between = at - std::floor(at), here = one(place) * (1 - between) + one(std::min(place + 1, clip.end - 1)) * between;
        dry.push_back(here * 256 * clip.volume);
    }
    // A small room around it: soft, duller echoes, not the same ones at the left and the right, gone in a quarter of a second
    struct Echo {
        double at, level; // (seconds)
    };
    static constexpr Echo kRoom[2][4] = {{{0.031, 0.20}, {0.067, 0.15}, {0.113, 0.10}, {0.179, 0.06}}, {{0.041, 0.20}, {0.079, 0.14}, {0.131, 0.09}, {0.197, 0.05}}};
    constexpr double kRate = 42954545.0 / 3 / 384; // (the sound chip's)
    std::vector<double> dull(dry.size()); // (what the walls give back: the highs lost)
    double low = 0;
    for (size_t i = 0; i < dry.size(); i++) {
        dull[i] = low += (dry[i] - low) * 0.30;
    }
    const size_t frames = dry.size() + static_cast<size_t>(0.2 * kRate);
    out.reserve(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        for (const auto &side : kRoom) {
            double sum = i < dry.size() ? dry[i] : 0;
            for (const Echo &echo : side) {
                const size_t late = static_cast<size_t>(echo.at * kRate);
                sum += i >= late && i - late < dull.size() ? dull[i - late] * echo.level : 0;
            }
            out.push_back(static_cast<int16_t>(std::clamp(sum, -32767.0, 32767.0)));
        }
    }
    return out;
}

} // namespace port
