// SPDX-License-Identifier: GPL-3.0-only
//
// solo: the fighters' portraits for our own screens, made on the player's PC from the player's own game file
// (--make-portraits FILE; the launcher asks for it once): the cursor goes over all of character select unseen, each
// portrait and small face is taken as the game draws it (solo_screens.cpp), its edge cleaned, and all are written to
// one file, which solo_menu.cpp reads. Nothing of the game's art comes with the program.
#include "game.h"
#include "port.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace {

constexpr int kFighters = 19;
constexpr int kWide = 448, kHigh = 224;          // a portrait's place in what the game draws (512 x 288, from 64, 32)
constexpr int kFaceWide = 36, kFaceHigh = 27;    // a small face, out of the 44 x 44 taken round its middle
constexpr uint32_t kEdge = 0xFF04030Au;          // the clean dark edge (red in the low byte)
constexpr uint32_t kColour = 0x00FFFFFFu;

using Mask = std::vector<uint8_t>;
std::map<std::string, std::vector<uint32_t>> g_portraits, g_faces; // (by the fighter's key)

struct Grid {
    int w, h;
    bool In(int x, int y) const {
        return x >= 0 && y >= 0 && x < w && y < h;
    }
    size_t At(int x, int y) const {
        return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
    }
};

// How many of the four beside it are set (at the picture's edge the dot itself stands for the one missing)
int Beside(const Grid &g, const Mask &m, int x, int y) {
    const auto at = [&](int a, int b) { return m[g.At(std::clamp(a, 0, g.w - 1), std::clamp(b, 0, g.h - 1))] ? 1 : 0; };
    return at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1);
}

// The 3 x 3 round each dot: all of it set (`all`), or any; outside the picture nothing is
Mask Round(const Grid &g, const Mask &m, bool all) {
    Mask out(m.size());
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            int n = 0;
            for (int k = 0; k < 9; k++) {
                const int a = x + k % 3 - 1, b = y + k / 3 - 1;
                n += g.In(a, b) && m[g.At(a, b)];
            }
            out[g.At(x, y)] = all ? n == 9 : n > 0;
        }
    }
    return out;
}

// The parts that hang together, numbered from 1 (0: not set); `corners`: over corners too
std::vector<int> Parts(const Grid &g, const Mask &m, bool corners, int &count) {
    std::vector<int> part(m.size(), 0);
    std::vector<size_t> todo;
    count = 0;
    for (size_t from = 0; from < m.size(); from++) {
        if (!m[from] || part[from]) {
            continue;
        }
        part[from] = ++count;
        todo.assign(1, from);
        while (!todo.empty()) {
            const size_t at = todo.back();
            todo.pop_back();
            const int x = static_cast<int>(at % static_cast<size_t>(g.w)), y = static_cast<int>(at / static_cast<size_t>(g.w));
            for (int k = 0; k < 9; k++) {
                const int dx = k % 3 - 1, dy = k / 3 - 1;
                if ((dx || dy) && (corners || !dx || !dy) && g.In(x + dx, y + dy)) {
                    const size_t next = g.At(x + dx, y + dy);
                    if (m[next] && !part[next]) {
                        part[next] = count;
                        todo.push_back(next);
                    }
                }
            }
        }
    }
    return part;
}

template <class T> void Put(std::vector<uint8_t> &out, const T *data, size_t count) {
    const uint8_t *from = reinterpret_cast<const uint8_t *>(data);
    out.insert(out.end(), from, from + count * sizeof(T));
}

// The large portrait: single bumps off its edge and notches filled, a dark line round it, its 255 most used colours
bool PutPortrait(std::vector<uint8_t> &out, const std::string &key, const std::vector<uint32_t> &drawn) {
    const Grid g = {kWide, kHigh};
    std::vector<uint32_t> px(static_cast<size_t>(kWide) * kHigh);
    Mask on(px.size());
    for (int y = 0; y < kHigh; y++) {
        for (int x = 0; x < kWide; x++) {
            const uint32_t c = drawn[static_cast<size_t>(y + 32) * 512 + static_cast<size_t>(x + 64)];
            px[g.At(x, y)] = c & kColour;
            on[g.At(x, y)] = c != 0;
        }
    }
    const Mask was = on;
    for (int turn = 0; turn < 2; turn++) {
        const Mask before = on;
        for (int y = 0; y < kHigh; y++) {
            for (int x = 0; x < kWide; x++) {
                const int n = Beside(g, before, x, y);
                int round = 0; // (of the eight round it: a bump on an edge has three, a thin line one or two: Oro's hair stays whole)
                for (int k = 0; k < 9; k++) {
                    const int a = x + k % 3 - 1, b = y + k / 3 - 1;
                    round += k != 4 && g.In(a, b) && before[g.At(a, b)];
                }
                on[g.At(x, y)] = before[g.At(x, y)] ? n > 1 || (round > 0 && round < 3) : n >= 3;
            }
        }
    }
    int wide = 0, high = 0;
    std::map<uint32_t, int> used;
    for (int y = 0; y < kHigh; y++) {
        for (int x = 0; x < kWide; x++) {
            const size_t i = g.At(x, y);
            if (!on[i]) {
                continue;
            }
            if (!was[i] || Beside(g, on, x, y) < 4) {
                px[i] = kEdge & kColour;
            }
            used[px[i]]++;
            wide = std::max(wide, x + 1), high = std::max(high, y + 1);
        }
    }
    if (used.empty()) {
        return false;
    }
    std::vector<std::pair<uint32_t, int>> most(used.begin(), used.end());
    std::stable_sort(most.begin(), most.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
    most.resize(std::min<size_t>(most.size(), 255));
    std::array<uint32_t, 256> table{};
    std::map<uint32_t, uint8_t> index;
    for (size_t i = 0; i < most.size(); i++) {
        table[i + 1] = most[i].first | 0xFF000000u;
        index[most[i].first] = static_cast<uint8_t>(i + 1);
    }
    for (const auto &[colour, count] : used) { // (one fighter has a few more: the rarest take the nearest)
        if (index.count(colour)) {
            continue;
        }
        int best = 1 << 30;
        for (size_t i = 0; i < most.size(); i++) {
            int far = 0;
            for (int shift = 0; shift < 24; shift += 8) {
                const int d = static_cast<int>(colour >> shift & 0xFF) - static_cast<int>(most[i].first >> shift & 0xFF);
                far += d * d;
            }
            if (far < best) {
                best = far;
                index[colour] = static_cast<uint8_t>(i + 1);
            }
        }
    }
    char name[8] = {};
    memcpy(name, key.data(), std::min<size_t>(key.size(), 8));
    const uint16_t size[2] = {static_cast<uint16_t>(wide), static_cast<uint16_t>(high)};
    Put(out, name, 8);
    Put(out, size, 2);
    Put(out, table.data(), table.size());
    for (int y = 0; y < high; y++) {
        for (int x = 0; x < wide; x++) {
            out.push_back(on[g.At(x, y)] ? index[px[g.At(x, y)]] : 0);
        }
    }
    return true;
}

// The small face, cut round. Behind the head the game has a black disc: the black that reaches the rim through gaps
// three dots wide goes, but for the line round the head; black hair and outlines stay
void PutFace(std::vector<uint8_t> &out, const std::vector<uint32_t> &drawn) {
    const Grid g = {kFaceWide, kFaceHigh};
    const size_t all = static_cast<size_t>(kFaceWide) * kFaceHigh;
    const auto within = [](int x, int y, double a, double b) { return (x - 17.5) / a * ((x - 17.5) / a) + (y - 13) / b * ((y - 13) / b); };
    std::vector<uint32_t> px(all);
    Mask inside(all), black(all), open(all);
    for (int y = 0; y < kFaceHigh; y++) {
        for (int x = 0; x < kFaceWide; x++) {
            const size_t i = g.At(x, y);
            px[i] = drawn[static_cast<size_t>(y + 12) * 44 + static_cast<size_t>(x + 7)] & kColour;
            inside[i] = within(x, y, 18.2, 13.7) <= 1;
            black[i] = px[i] == 0;
            open[i] = black[i] || !inside[i];
        }
    }
    open = Round(g, Round(g, open, true), false);
    int count = 0;
    const std::vector<int> behind = Parts(g, open, false, count);
    Mask reaches(static_cast<size_t>(count) + 1);
    for (size_t i = 0; i < all; i++) {
        reaches[static_cast<size_t>(behind[i])] |= open[i] && !inside[i];
    }
    Mask head(all), shown(all);
    for (size_t i = 0; i < all; i++) {
        head[i] = inside[i] && !(open[i] && reaches[static_cast<size_t>(behind[i])]);
        shown[i] = head[i] && !black[i];
    }
    // (loose dots at the rim, of the ring round the faces)
    const std::vector<int> part = Parts(g, shown, true, count);
    std::vector<int> size(static_cast<size_t>(count) + 1);
    for (const int p : part) {
        size[static_cast<size_t>(p)] += p != 0;
    }
    const int largest = *std::max_element(size.begin(), size.end());
    Mask lit(all), dark(all);
    for (int y = 0; y < kFaceHigh; y++) {
        for (int x = 0; x < kFaceWide; x++) {
            const size_t i = g.At(x, y);
            if (part[i] && size[static_cast<size_t>(part[i])] < largest * .06 && within(x, y, 16, 11.5) > 1) {
                px[i] = 0;
            } else {
                lit[i] = shown[i];
            }
        }
    }
    // (black away from any of it: the disc's again. Kept: beside what is lit, or shut in by it)
    for (size_t i = 0; i < all; i++) {
        dark[i] = !lit[i];
    }
    const std::vector<int> gaps = Parts(g, dark, false, count);
    Mask outside(static_cast<size_t>(count) + 1);
    for (int y = 0; y < kFaceHigh; y++) {
        for (int x = 0; x < kFaceWide; x++) {
            outside[static_cast<size_t>(gaps[g.At(x, y)])] |= x == 0 || y == 0 || x == kFaceWide - 1 || y == kFaceHigh - 1;
        }
    }
    const Mask nearLit = Round(g, lit, false);
    for (int y = 0; y < kFaceHigh; y++) {
        for (int x = 0; x < kFaceWide; x++) {
            const size_t i = g.At(x, y);
            int n = 0; // (lit ones round it)
            for (int k = 0; k < 9; k++) {
                const int a = x + k % 3 - 1, b = y + k / 3 - 1;
                n += k != 4 && g.In(a, b) && lit[g.At(a, b)];
            }
            const bool shut = lit[i] || !outside[static_cast<size_t>(gaps[i])];
            const bool rim = within(x, y, 18.2, 13.7) > .8;
            const bool keep = head[i] && (nearLit[i] || shut) && !(rim && (!lit[i] || n <= 2));
            px[i] = keep ? px[i] | 0xFF000000u : 0;
        }
    }
    Put(out, px.data(), px.size());
}

// Gill's (solo_screens.cpp, MakeGill): the picture of the page after his fight, turned to the right as the others look; his face off the life bar,
// without the bar's plate, its white edge and its red frame (as assets/solo/ui/gill.py did it first)
bool PutGill(std::vector<uint8_t> &out, const std::vector<uint32_t> &page, const std::vector<uint32_t> &bar) {
    int left = 512, right = -1;
    std::vector<uint32_t> colours;
    for (int y = 32; y < 240; y++) {
        for (int x = 0; x < 512; x++) {
            if (const uint32_t c = page[static_cast<size_t>(y) * 512 + x]) {
                left = std::min(left, x), right = std::max(right, x);
                colours.push_back(c);
            }
        }
    }
    std::sort(colours.begin(), colours.end());
    colours.erase(std::unique(colours.begin(), colours.end()), colours.end());
    if (right < left || colours.size() > 255) {
        return false;
    }
    std::array<uint32_t, 256> table{};
    std::copy(colours.begin(), colours.end(), table.begin() + 1);
    const uint16_t size[2] = {static_cast<uint16_t>(right - left + 1), 208};
    Put(out, "gill\0\0\0", 8);
    Put(out, size, 2);
    Put(out, table.data(), table.size());
    for (int y = 32; y < 240; y++) {
        for (int x = right; x >= left; x--) {
            const uint32_t c = page[static_cast<size_t>(y) * 512 + x];
            out.push_back(c ? static_cast<uint8_t>(std::lower_bound(colours.begin(), colours.end(), c) - colours.begin() + 1) : 0);
        }
    }
    const Grid g = {36, 21}; // (its place on the bar: from 6, 13)
    const auto dot = [&](int x, int y) { return bar[static_cast<size_t>(y + 13 + 32) * 512 + static_cast<size_t>(x + 6)]; };
    Mask plate(36 * 21), behind(36 * 21);
    std::vector<std::pair<int, int>> todo;
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            const uint32_t c = dot(x, y);
            const int r = c & 255, green = c >> 8 & 255, b = c >> 16 & 255;
            const bool shade = r >= 160 && r <= 184 && r - green == 32 && b >= 120 && b <= 152; // (the plate's own shade, measured in this fight)
            plate[g.At(x, y)] = !c || shade || ((c & 255) > 185 && (c >> 8 & 255) > 200 && (c >> 16 & 255) > 205);
            if (x == 0 || y == 0 || x == g.w - 1 || y == g.h - 1) {
                todo.emplace_back(x, y);
            }
        }
    }
    while (!todo.empty()) {
        const auto [x, y] = todo.back();
        todo.pop_back();
        if (g.In(x, y) && plate[g.At(x, y)] && !behind[g.At(x, y)]) {
            behind[g.At(x, y)] = 1;
            for (const auto &[a, b] : {std::pair{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}}) {
                todo.emplace_back(a, b);
            }
        }
    }
    std::vector<uint32_t> face(static_cast<size_t>(kFaceWide) * kFaceHigh);
    for (int y = 0; y < g.h; y++) {
        for (int x = 0; x < g.w; x++) {
            const uint32_t c = dot(x, y) | 0xFF000000u;
            const int r = c & 255, green = c >> 8 & 255, b = c >> 16 & 255;
            const double u = (x - 17.5) / 17.6, v = (y + 4 - 13.5) / 12.6;
            if (!behind[g.At(x, y)] && u * u + v * v <= 1 && (u * u + v * v < .55 || (!(r > 185 && green > 185 && b > 185) && !(r > 100 && green < 45 && b < 45)))) {
                face[static_cast<size_t>(y + 4) * kFaceWide + static_cast<size_t>(x)] = c;
            }
        }
    }
    Put(out, face.data(), face.size());
    return true;
}

} // namespace

namespace port {

void KeepPortraits() {
    cps3recomp::g_solo.portraitDrawn = [](const char *key, const std::vector<uint32_t> &drawn, bool face) {
        (face ? g_faces : g_portraits)[key] = drawn;
        if (const char *folder = getenv("SOLO_KEEP_DRAWN"); folder && !face) { // (the checks: as the game drew it, 512 x 288)
            std::ofstream(std::filesystem::u8path(std::string(folder) + "/" + key + ".raw"), std::ios::binary).write(reinterpret_cast<const char *>(drawn.data()), static_cast<std::streamsize>(drawn.size() * 4));
        }
    };
}

// The controls that take the cursor over everyone: a press every 45 frames once character select is open
Movie PortraitsMovie() {
    Movie m;
    for (uint64_t i = 0; i < 21; i++) {
        m.changes[1440 + 45 * i] = {1, 0, 0, 0};
        m.changes[1443 + 45 * i] = {0, 0, 0, 0};
    }
    return m;
}

bool WritePortraits(const std::string &path, std::string &error) {
    std::vector<uint8_t> out;
    uint32_t count = 0;
    Put(out, "SOLOFTR2", 8);
    Put(out, &count, 1);
    for (const auto &[key, drawn] : g_portraits) {
        const auto face = g_faces.find(key);
        if (key != "gill" && face != g_faces.end() && PutPortrait(out, key, drawn)) {
            PutFace(out, face->second);
            count++;
        }
    }
    if (count != kFighters) {
        error = std::to_string(count) + " portraits of " + std::to_string(kFighters);
        return false;
    }
    if (const auto page = g_portraits.find("gill"), bar = g_faces.find("gill"); page != g_portraits.end() && bar != g_faces.end() && PutGill(out, page->second, bar->second)) {
        count++;
    }
    memcpy(out.data() + 8, &count, 4);
    // (whole or not at all: written beside it first)
    const std::filesystem::path to = std::filesystem::u8path(path), part = std::filesystem::u8path(path + ".part");
    std::error_code failed;
    std::filesystem::create_directories(to.parent_path(), failed);
    std::ofstream file(part, std::ios::binary);
    file.write(reinterpret_cast<const char *>(out.data()), static_cast<std::streamsize>(out.size()));
    file.close();
    if (!file) {
        error = "cannot write " + path;
        return false;
    }
    std::filesystem::rename(part, to, failed);
    error = failed ? "cannot write " + path : "";
    return !failed;
}

} // namespace port
