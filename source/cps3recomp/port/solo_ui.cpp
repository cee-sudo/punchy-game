// SPDX-License-Identifier: GPL-3.0-only
// solo: the main menu and its pages drawn live (solo_ui.h). The numbers are the mockup's (assets/solo/ui: menu.py, screens.py, heavybag.py), where each
// was settled with the user; letters, titles, the coast, the land's triangles and the bag's swing come from there too (solo_ui_data.inc)
#include "solo_ui.h"
#include "../runtime/solo_tour.h"
#include "solo_help.inc"
#include "solo_moves.inc"
#include "solo_signs.h"

#include "../runtime/game.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <numeric>

namespace port::ui {
namespace {

struct Sprite {
    const char *name;
    int w, h;
    const char *dots; // (w x h of them: . nothing, # ink, o orange)
};
#include "solo_ui_data.inc"

constexpr double kPi = 3.14159265358979323846, kDot = 1080.0 / 224 / (1920.0 / 512); // (kDot: how much taller than wide a dot is shown)
constexpr Rgb kPaper{238, 234, 224}, kInk{18, 18, 20}, kHot{255, 106, 0}, kGrid{160, 156, 148}, kBack{212, 208, 199}, kSoft{225, 221, 210}, kRing{190, 185, 173}, kGrey{124, 122, 117},
    kPale{206, 202, 190}, kFlat{146, 144, 138}, kNetLine{133, 131, 125}, kFresh{206, 203, 195};
constexpr int kBeat = 120, kReach = 44; // (one pulse: a bar of the music, or without it so many ticks; how far the grey dots go)
constexpr double kLean = .5; // (every slanted edge: one dot aside for two up, so that its steps are all alike: "make this line of pixels no broken", the user, 2026-12-28)
constexpr double kTilt = 22 * kPi / 180;
constexpr const char *kVersion = "VER 0.5.10";

double Clamp(double x) {
    return std::clamp(x, 0.0, 1.0);
}
double Ease(double x) {
    x = Clamp(x);
    return x * x * (3 - 2 * x);
}
double Quick(double x) {
    x = 1 - Clamp(x);
    return 1 - x * x * x;
}
int Round(double v) {
    return static_cast<int>(std::lround(v));
}
double Wrap(double degrees) { // (the shorter way round)
    degrees = std::fmod(degrees + 180, 360);
    return degrees + (degrees < 0 ? 360 : 0) - 180;
}
double Quickly(double degrees) { // (how long the globe takes to turn that far)
    return std::round(16 + std::fabs(degrees) * 0.1);
}
Rgb Mix(Rgb a, Rgb b, double k) {
    return {Round(a.r + (b.r - a.r) * k), Round(a.g + (b.g - a.g) * k), Round(a.b + (b.b - a.b) * k)};
}
uint32_t Pack(Rgb c) {
    return 0xFF000000u | static_cast<uint32_t>(c.b) << 16 | static_cast<uint32_t>(c.g) << 8 | static_cast<uint32_t>(c.r);
}

struct Spot {
    double x, y;
};
using Shape = std::vector<Spot>;

// ---- Drawing, on hard dots ----
struct Paper {
    uint32_t *px;
    const std::vector<uint8_t> *only = nullptr; // (only where this is set)

    void Dot(int x, int y, uint32_t c) const {
        if (x >= 0 && y >= 0 && x < kWide && y < kHigh) {
            const size_t at = static_cast<size_t>(y) * kWide + x;
            if (!only || (*only)[at]) {
                px[at] = c;
            }
        }
    }
    void Box(double x0, double y0, double x1, double y1, Rgb colour) const { // (both ends drawn)
        const uint32_t c = Pack(colour);
        const int left = std::max(static_cast<int>(x0), 0), right = std::min(static_cast<int>(x1), kWide - 1);
        for (int y = std::max(static_cast<int>(y0), 0); y <= std::min(static_cast<int>(y1), kHigh - 1); y++) {
            for (int x = left; x <= right; x++) {
                Dot(x, y, c);
            }
        }
    }
    void Frame(double x0, double y0, double x1, double y1, Rgb c) const {
        Box(x0, y0, x1, y0, c);
        Box(x0, y1, x1, y1, c);
        Box(x0, y0, x0, y1, c);
        Box(x1, y0, x1, y1, c);
    }
    void Line(Spot a, Spot b, Rgb colour, int width = 1) const {
        const uint32_t c = Pack(colour);
        int x = static_cast<int>(a.x), y = static_cast<int>(a.y);
        const int x1 = static_cast<int>(b.x), y1 = static_cast<int>(b.y), dx = std::abs(x1 - x), dy = std::abs(y1 - y), sx = x1 < x ? -1 : 1, sy = y1 < y ? -1 : 1;
        if ((dx | dy) > 4000) {
            return;
        }
        if (dy > 6 && std::abs(dy - 2 * dx) <= 2) { // (a slanted edge: even steps, whatever its ends' last dot)
            for (int n = 0; n <= dy; n++) {
                const int at = sy > 0 ? x + sx * (n / 2) : x1 - sx * (n / 2), line = std::min(y, y1) + n; // (counted from its top, whichever way it is given)
                Box(at - (width > 1), line, at, line, colour);
            }
            return;
        }
        const bool flat = dx > dy;
        for (int e = flat ? 2 * dy - dx : 2 * dx - dy, n = std::max(dx, dy); n >= 0; n--) {
            Dot(x, y, c);
            if (width > 1) {
                Dot(x - !flat, y - flat, c);
            }
            if (e >= 0) {
                (flat ? y : x) += flat ? sy : sx;
                e -= 2 * std::max(dx, dy);
            }
            e += 2 * std::min(dx, dy);
            (flat ? x : y) += flat ? sx : sy;
        }
    }
    void Fill(Shape p, Rgb colour) const { // (its edges with it)
        for (Spot &s : p) { // (on whole dots, as Line has them: else a dot here and there between the edge and the filling stays empty)
            s = {std::trunc(s.x), std::trunc(s.y)};
        }
        const uint32_t c = Pack(colour);
        double top = 1e9, foot = -1e9;
        for (const Spot &s : p) {
            top = std::min(top, s.y), foot = std::max(foot, s.y);
        }
        std::vector<double> cuts;
        for (int y = std::max(0, static_cast<int>(top)); y <= std::min(kHigh - 1, static_cast<int>(foot)); y++) {
            cuts.clear();
            for (size_t i = 0; i < p.size(); i++) {
                const Spot &a = p[i], &b = p[(i + 1) % p.size()];
                if ((a.y <= y) != (b.y <= y)) {
                    const double across = b.x - a.x, down = b.y - a.y;
                    const bool even = std::fabs(down) > 6 && std::fabs(std::fabs(down) - 2 * std::fabs(across)) <= 2; // (as Line)
                    const Spot &top = a.y < b.y ? a : b, &low = a.y < b.y ? b : a;
                    cuts.push_back(even ? top.x + (low.x < top.x ? -1 : 1) * (static_cast<int>(y - top.y) / 2) : a.x + (y - a.y) * across / down);
                }
            }
            std::sort(cuts.begin(), cuts.end());
            for (size_t i = 0; i + 1 < cuts.size(); i += 2) {
                for (int x = std::max(0, static_cast<int>(std::ceil(cuts[i]))); x <= std::min<double>(kWide - 1, cuts[i + 1]); x++) {
                    Dot(x, y, c);
                }
            }
        }
        for (size_t i = 0; i < p.size(); i++) {
            Line(p[i], p[(i + 1) % p.size()], colour);
        }
    }
    void Round(double x0, double y0, double x1, double y1, Rgb colour, int ring = 0) const { // (an ellipse in that box; ring: only its edge, so thick)
        const uint32_t c = Pack(colour);
        const int l = static_cast<int>(x0), t = static_cast<int>(y0), r = static_cast<int>(x1), b = static_cast<int>(y1);
        const double cx = (l + r) / 2.0, cy = (t + b) / 2.0, w = (r - l + 1) / 2.0, h = (b - t + 1) / 2.0;
        for (int y = std::max(t, 0); y <= std::min(b, kHigh - 1); y++) {
            for (int x = std::max(l, 0); x <= std::min(r, kWide - 1); x++) {
                const double u = x - cx, v = y - cy;
                if (u * u / (w * w) + v * v / (h * h) <= 1 && (!ring || u * u / ((w - ring) * (w - ring)) + v * v / ((h - ring) * (h - ring)) > 1)) {
                    Dot(x, y, c);
                }
            }
        }
    }
    // A sprite, or as much of it as `from` to `to` (columns), nothing outside the columns `left` to `right` of the picture
    void Put(const Sprite &s, int x, int y, Rgb ink, Rgb hot = kHot, int from = 0, int to = 9999, int left = 0, int right = kWide) const {
        for (int v = 0; v < s.h; v++) {
            for (int u = from; u < std::min(to, s.w); u++) {
                if (const char d = s.dots[v * s.w + u]; d != '.' && x + u >= left && x + u < right) {
                    Dot(x + u, y + v, Pack(d == 'o' ? hot : ink));
                }
            }
        }
    }
    void Triangle(double x, int y, int way) const { // (beside what can be changed: way -1 left, 1 right; y its middle)
        for (int i = 0; i < 5; i++) {
            const int q = ui::Round(x) + (way < 0 ? i : -i);
            Box(q, y - i, q, y + i, kHot);
        }
    }
    void Plate(int x0, int y0, int x1, int y1, Rgb c) const { // (a bar, a small square out of its bottom right corner)
        if (x1 - x0 >= 5) {
            Box(x0, y0, x1, y1 - 2, c);
            Box(x0, y0, x1 - 3, y1, c);
        }
    }
};

template <size_t N> const Sprite *Find(const Sprite (&all)[N], const std::string &name) {
    for (const Sprite &s : all) {
        if (name == s.name) {
            return &s;
        }
    }
    return nullptr;
}
template <size_t N> const Sprite *Glyph(const Sprite (&all)[N], char c) {
    for (const Sprite &s : all) {
        if (s.name[0] == toupper(static_cast<unsigned char>(c))) {
            return &s;
        }
    }
    return nullptr;
}
// Words: the menu's own letters, 12 dots tall (closer together where there is little room), and the small print
int WordsWide(const std::string &text, int gap) {
    int w = -gap;
    for (const char c : text) {
        const Sprite *s = Glyph(kTall, c);
        w += (s ? s->w : 5) + gap;
    }
    return std::max(w, 0);
}
int Gap(const std::string &text, int room) {
    return WordsWide(text, 2) <= room ? 2 : 1;
}
int WordsWidth(const std::string &text, int room = 999) {
    return WordsWide(text, Gap(text, room));
}
void Words(const Paper &p, int x, int y, const std::string &text, Rgb c, int room = 999, int much = 9999, int left = 0, int right = kWide) { // (much: only so many of its columns)
    const int gap = Gap(text, room), from = x;
    for (const char ch : text) {
        const Sprite *s = Glyph(kTall, ch);
        if (s) {
            p.Put(*s, x, y, c, kHot, 0, from + much - x, left, right);
        }
        x += (s ? s->w : 5) + gap;
    }
}
[[maybe_unused]] int TinyWidth(const std::string &text) {
    int w = 0;
    for (const char c : text) {
        const Sprite *s = Glyph(kTiny, c);
        w += c == ' ' ? 4 : s ? s->w + 1 : 3;
    }
    return w;
}
std::vector<std::string> Broken(const std::string &text, int room, int (*width)(const std::string &) = TinyWidth) { // (into lines no wider than that)
    std::vector<std::string> out;
    std::string line;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at), with = line.empty() ? word : line + " " + word;
        if (!line.empty() && width(with) > room) {
            out.push_back(line);
            line = word;
        } else {
            line = with;
        }
        at = end + 1;
    }
    out.push_back(line);
    return out;
}
void Tiny(const Paper &p, int x, int y, const std::string &text, Rgb c) {
    for (const char ch : text) {
        const Sprite *s = Glyph(kTiny, ch);
        if (s) {
            p.Put(*s, x, y, c);
        }
        x += ch == ' ' ? 4 : s ? s->w + 1 : 3;
    }
}

// ---- The stages: the countries on the globe, and the original's own names and times for them (read in pictures of its FIRST STAGE screen, 2026-12-28:
// docs/knowledge/GAME.md of the trainer's repo). Where Urien's, Akuma's and Gill's are is not known to us: only in Sparring's list
struct Country {
    const char *name;
    double lon, lat;
};
constexpr Country kCountries[] = {{"U.S.A.", -74, 41}, {"BRAZIL", -46, -24}, {"ENGLAND", 0, 51.5}, {"KENYA", 37, -1}, {"GERMANY", 10, 51},
                                  {"JAPAN", 136, 36}, {"HONG KONG", 114, 22}, {"RUSSIA", 60, 60}, {"CHINA", 116, 38}, {"FRANCE", 3, 45.5},
                                  {"JUNGLE", -90, 17}, {"FOREST", 141, 43}, {"TEMPLE", 31, 27}};
constexpr int kJungle = 10; // (the first of the three only World Tour has)
constexpr int kNations = static_cast<int>(std::size(kCountries));
struct Venue {
    int stage, country;
    const char *name, *time;
};
constexpr Venue kVenues[] = {{2, 0, "SUBWAY STATION", "1:31 AM"}, {12, 0, "SUBWAY STATION", ""}, {8, 5, "A ROAD IN KYOTO", "5:51 PM"}, {18, 5, "RINDO-KAN DOJO", "6:15 AM"}, {3, 5, "CASTLE ROOF", ""},
                             {13, 1, "SANTOS HARBOR", "11:18 AM"}, {10, 1, "SANTOS HARBOR", "4:48 PM"}, {4, 6, "SHOPPING DISTRICT", "7:45 PM"}, {11, 6, "SHOPPING DISTRICT", "10:22 PM"},
                             {6, 7, "MOSQUE", "5:15 PM"}, {20, 7, "MOSQUE", "12:50 PM"}, {5, 2, "MAIN STREET", "11:05 AM"}, {17, 8, "CHINESE RESTAURANT", "2:00 PM"}, {21, 9, "CLUB METRO", "11:29 PM"},
                             {9, 3, "SAVANNA", ""}, {7, 4, "GREEN HOUSE", ""}, {14, -1, "JUNGLE RUINS", ""}, {15, -1, "FOREST", "GREEN MOON"}, {16, -1, "FOREST", "RED MOON"}, {1, -1, "TEMPLE", ""}, {0, -1, "RANDOM", ""}};
// World Tour: every fight at its place, the original's stages until each is made again in 3D (the user, 2026-12-31). Where the jungle, the forest and the temple are, the original
// does not say: they have a dot of their own, only here
const Venue &VenueOf(int stage) {
    for (const Venue &v : kVenues) {
        if (v.stage == stage) {
            return v;
        }
    }
    return kVenues[0];
}
int CountryOf(int fight) {
    const int stage = cps3recomp::kTour[fight].stage, country = VenueOf(stage).country;
    return country >= 0 ? country : stage == 14 ? kJungle : stage == 1 ? kJungle + 2 : kJungle + 1;
}
bool HasMap(int country) {
    for (int i = 0; i < cps3recomp::kTourFights; i++) {
        if (CountryOf(i) == country) {
            return true;
        }
    }
    return false;
}
std::vector<int> MapsOf(int country) { // (its fights)
    std::vector<int> out;
    for (int i = 0; i < cps3recomp::kTourFights; i++) {
        if (CountryOf(i) == country) {
            out.push_back(i);
        }
    }
    return out;
}
bool Together(int fight, int other) { // (the same place, in the original's two versions of it or in one)
    const Venue &a = VenueOf(cps3recomp::kTour[fight].stage), &b = VenueOf(cps3recomp::kTour[other].stage);
    return CountryOf(fight) == CountryOf(other) && !strcmp(a.name, b.name);
}
// Their pictures, made from the player's own game (assets/solo/ui/export.py): beside the portraits. Without the file: plain grey
struct Views {
    static constexpr int kRemadeFrom = 100; // (a remade stage's 3D picture: its number and this; World Tour's alone)
    static constexpr int kSizes[3][2] = {{232, 98}, {128, 54}, {84, 40}};
    std::vector<uint8_t> all;
    Views() {
        const auto at = std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())).parent_path() / "solo_stages.bin";
        std::ifstream in(at, std::ios::binary);
        all.assign(std::istreambuf_iterator<char>(in), {});
        if (all.size() < 8 || memcmp(all.data(), "SSTG", 4)) {
            all.clear();
        }
    }
    const uint8_t *Of(int stage, int size) const {
        size_t one = 4, in = 4;
        for (int i = 0; i < 3; i++) {
            one += static_cast<size_t>(kSizes[i][0]) * kSizes[i][1] * 3;
            in += i < size ? static_cast<size_t>(kSizes[i][0]) * kSizes[i][1] * 3 : 0;
        }
        for (size_t at = 8; at + one <= all.size(); at += one) {
            if (all[at] == stage) {
                return all.data() + at + in;
            }
        }
        return stage > kRemadeFrom ? Of(stage - kRemadeFrom, size) : nullptr; // (made without a graphics card that can: the original's)
    }
};
// A stage's picture, rolled down from the line above it; the last one pushed out sideways (came: ticks since)
void ShowView(const Paper &p, int x, int y, int size, int stage, double t, double came = 99, int last = -1, int way = 1) {
    static const Views views;
    const double k = Quick(t / 10);
    const int w = Views::kSizes[size][0], h = Views::kSizes[size][1];
    if (k <= 0) {
        return;
    }
    const int shift = last >= 0 ? Round(w * Quick(came / 9)) : w, tall = std::max(1, Round(h * k)); // (how far the new one has come)
    for (int v = 0; v < tall; v++) {
        for (int u = 0; u < w; u++) {
            const int from = way > 0 ? u + shift : u - shift; // (in the last one's own columns; past them the new one's)
            const bool old = shift < w && from >= 0 && from < w;
            const uint8_t *pic = views.Of(old ? last : stage, size);
            const int column = old ? from : way > 0 ? u - (w - shift) : u + (w - shift), row = h - tall + v;
            const uint8_t *c = pic ? pic + (static_cast<size_t>(row) * w + std::clamp(column, 0, w - 1)) * 3 : nullptr;
            if (!(u >= w - 3 && v >= tall - 2)) { // (the buttons' notch)
                p.Dot(x + u, y + v, c ? Pack({c[0], c[1], c[2]}) : Pack(kPale));
            }
        }
    }
}

// (the fighters' heads, small: with World Tour's talk, below)
constexpr int kBustWide = 48, kBustHigh = 37;
const std::vector<uint32_t> &Bust(const std::string &key, bool right);
std::string BigName(const std::string &key);
void DrawPlace(const Paper &p, int fight, int was, double k, int across, uint64_t now, Rgb line); // (a city: with World Tour's talk, below)

// ---- The globe ----
struct Seen {
    double x, y, z;
};
struct Turned {
    double cx, cy, r, spin; // (radians)
    Seen operator()(double lon, double lat) const {
        const double a = lon * kPi / 180 + spin, b = lat * kPi / 180, x = std::cos(b) * std::sin(a), y0 = std::sin(b), z0 = std::cos(b) * std::cos(a);
        const double y = y0 * std::cos(kTilt) - z0 * std::sin(kTilt), z = y0 * std::sin(kTilt) + z0 * std::cos(kTilt);
        return {cx + x * r * kDot, cy - y * r, z};
    }
};
void Meridians(const Paper &p, const Turned &at, bool front, Rgb c) {
    const auto run = [&](auto place, int steps) {
        Seen u = place(0);
        for (int i = 1; i <= steps; i++) {
            const Seen v = place(i);
            if ((u.z > 0) == front && (v.z > 0) == front) {
                p.Line({u.x, u.y}, {v.x, v.y}, c);
            }
            u = v;
        }
    };
    for (int lon = -180; lon < 180; lon += 20) {
        run([&](int i) { return at(lon, -90 + i * 6); }, 30);
    }
    for (int lat = -60; lat <= 60; lat += 20) {
        run([&](int i) { return at(-180 + i * 6, lat); }, 60);
    }
}
// The land filled in, in low poly, out of the places, triangle by triangle, their edges light as they land; behind the front the edges fade into one flat grey
const std::vector<uint16_t> &Net() {
    static const std::vector<uint16_t> net = [] {
        std::vector<uint16_t> out;
        out.reserve(720 * 1440);
        for (size_t i = 0; i + 1 < std::size(kNet); i += 2) {
            out.insert(out.end(), kNet[i + 1], kNet[i]);
        }
        out.resize(720 * 1440);
        return out;
    }();
    return net;
}
void Land(uint32_t *px, const Turned &at, double p) {
    constexpr double kStep = 14, kFade = 26;
    static const double kEnd = [] {
        double far = 0;
        for (const Facet &f : kFacets) {
            far = f.inland ? std::max<double>(far, f.far) : far;
        }
        return far + kStep + kFade;
    }();
    static std::vector<uint32_t> grid;
    static std::vector<int16_t> full;
    grid.assign(static_cast<size_t>(kWide) * kHigh, 0);
    full.assign(static_cast<size_t>(kWide) * kHigh, int16_t{-1});
    Meridians({grid.data()}, at, true, kInk);
    const auto &net = Net();
    const double ct = std::cos(kTilt), st = std::sin(kTilt), cs = std::cos(at.spin), ss = std::sin(at.spin);
    for (int y = std::max(0, static_cast<int>(at.cy - at.r) - 1); y < std::min<double>(kHigh, at.cy + at.r + 1); y++) {
        for (int x = std::max(0, static_cast<int>(at.cx - at.r * kDot) - 1); x < std::min<double>(kWide, at.cx + at.r * kDot + 1); x++) {
            const double u = (x + 0.5 - at.cx) / (at.r * kDot), v = (at.cy - y - 0.5) / at.r, q = u * u + v * v;
            if (q >= 1) {
                continue;
            }
            const double w = std::sqrt(1 - q), gy = v * ct + w * st, z = -v * st + w * ct, gx = u * cs - z * ss, gz = u * ss + z * cs;
            const int row = std::clamp(static_cast<int>((90 - std::asin(std::clamp(gy, -1.0, 1.0)) * 180 / kPi) * 4), 0, 719);
            const int column = std::clamp(static_cast<int>((std::atan2(gx, gz) * 180 / kPi + 180) * 4), 0, 1439);
            const int t = net[static_cast<size_t>(row) * 1440 + column] - 1;
            if (t < 0) {
                continue;
            }
            const Facet &f = kFacets[t];
            if (p < 1) {
                const double s0 = f.m[0] * gx + f.m[1] * gy + f.m[2] * gz, s = s0 + f.m[3] * gx + f.m[4] * gy + f.m[5] * gz + f.m[6] * gx + f.m[7] * gy + f.m[8] * gz;
                if (const double open = Clamp((p * kEnd - f.far) / kStep); open < 1 && s0 / s < 1 - open) {
                    continue;
                }
            }
            full[static_cast<size_t>(y) * kWide + x] = static_cast<int16_t>(t);
        }
    }
    const uint32_t flat = Pack(kFlat), line = Pack(kNetLine);
    for (int i = 0; i < kWide * kHigh; i++) {
        const int t = full[i];
        if (t < 0) {
            continue;
        }
        px[i] = grid[i] ? line : flat;
        if (p < 1 && kFacets[t].inland) {
            for (const int by : {1, kWide}) {
                if (const int o = i >= by ? full[i - by] : -1; o >= 0 && o != t && kFacets[o].inland) {
                    px[i] = Pack(Mix(grid[i] ? kNetLine : kFlat, kFresh, Clamp(1 - (p * kEnd - kFacets[t].far - kStep) / kFade)));
                }
            }
        }
    }
}
void Coast(const Paper &p, const Turned &at) {
    Seen u{};
    bool begun = false;
    for (size_t i = 0; i < std::size(kCoast);) {
        if (kCoast[i] == 32767) {
            begun = false;
            i++;
            continue;
        }
        const Seen v = at(kCoast[i] / 100.0, kCoast[i + 1] / 100.0);
        i += 2;
        if (begun && u.z > 0 && v.z > 0) {
            p.Line({u.x, u.y}, {v.x, v.y}, kInk);
        }
        u = v;
        begun = true;
    }
}
// The grey print dots round a thing: smaller and smaller outwards, a ring of larger ones runs out through them on every beat
constexpr int kSizes[4][2] = {{3, 2}, {2, 2}, {2, 1}, {1, 1}};
void PrintDot(const Paper &p, double x, double y, double q, double beat, int least = 0) {
    int k = static_cast<int>(q / (kReach + 1) * 4);
    k = std::max(std::fabs(q - beat) < 7 ? std::max(0, k - 1) : k, least);
    const int w = kSizes[k][0], h = kSizes[k][1], l = Round(x - w / 2.0), t = Round(y - h / 2.0);
    const double g = Ease(1 - std::fabs(q - beat) / 11);
    p.Box(l, t, l + w - 1, t + h - 1, Mix(kSoft, kRing, g));
}
double BeatOut(double beat) {
    return std::fmod(beat, kBeat) / kBeat * (kReach + 26); // (at the edge right on the beat)
}
constexpr double kUnderLine = 44; // (character select: the strip at the top stays empty, the user, 2026-12-28)
void Halo(const Paper &p, double cx, double cy, double r, double beat, double spread = 1, double top = -99) { // (top: none above that line, they fade out towards it)
    for (int b = -40; b <= 40; b++) {
        for (int a = -45; a <= 45; a++) {
            const double x = cx + a * 8 + (b & 1) * 4, y = cy + b * 6, q = std::hypot((x - cx) / kDot, y - cy) - r - 5, far = q + std::max(0.0, top + 28 - y) * 1.6;
            if (q >= 0 && far <= kReach * spread) {
                PrintDot(p, x, y, far, BeatOut(beat));
            }
        }
    }
}

// ---- The cog of Options: the button's own, large and solid ----
void Cog(const Paper &p, double cx, double cy, double r, double turn, double yaw) {
    constexpr double kPitch = 0.34, kDeep = 0.17;
    using Ring = std::vector<std::pair<double, double>>;
    Ring tooth, hole, mark;
    for (int k = 0; k < 8; k++) {
        for (const auto &[a, q] : {std::pair{-0.3, 0.72}, {-0.17, 1.0}, {0.17, 1.0}, {0.3, 0.72}}) {
            tooth.push_back({a + kPi / 4 * k, q});
        }
    }
    for (int k = 0; k < 16; k++) {
        hole.push_back({kPi / 8 * k, 0.34});
    }
    for (int k = 0; k < 32; k++) {
        mark.push_back({kPi / 16 * k, 0.53});
    }
    const auto place = [&](const Ring &ring, double z) {
        Shape out;
        for (const auto &[a, q] : ring) {
            const double x0 = q * std::sin(a + turn), y0 = q * std::cos(a + turn), x = x0 * std::cos(yaw) + z * std::sin(yaw), w = -x0 * std::sin(yaw) + z * std::cos(yaw), y = y0 * std::cos(kPitch) - w * std::sin(kPitch);
            out.push_back({cx + x * r * kDot, cy - y * r});
        }
        return out;
    };
    const auto draw = [&](const Shape &s, Rgb c, int width = 1) {
        for (size_t i = 0; i < s.size(); i++) {
            p.Line(s[i], s[(i + 1) % s.size()], c, width);
        }
    };
    const Shape A = place(tooth, kDeep), B = place(tooth, -kDeep), a = place(hole, kDeep), b = place(hole, -kDeep);
    draw(B, kBack);
    draw(b, kBack);
    for (size_t i = 0; i < A.size(); i++) {
        p.Line(A[i], B[i], kGrid);
    }
    for (size_t i = 0; i < a.size(); i++) {
        p.Line(a[i], b[i], kGrid);
    }
    draw(place(mark, kDeep), kGrid);
    draw(A, kInk, 2);
    draw(a, kInk);
}

// ---- The sparring bag: a wire model moved by the mockup's physics simulation (heavybag.py), its picture for each tick from there ----
struct V3 {
    double x, y, z;
    V3 operator+(const V3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(double k) const { return {x * k, y * k, z * k}; }
    double Dot(const V3 &o) const { return x * o.x + y * o.y + z * o.z; }
};
Shape Hull(Shape s) { // (the smallest rounded-out shape holding all the points)
    std::sort(s.begin(), s.end(), [](const Spot &a, const Spot &b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    Shape out;
    for (int run = 0; run < 2; run++) {
        Shape h;
        for (const Spot &q : s) {
            while (h.size() > 1) {
                const Spot &a = h[h.size() - 2], &b = h.back();
                if ((b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x) > 0) {
                    break;
                }
                h.pop_back();
            }
            h.push_back(q);
        }
        out.insert(out.end(), h.begin(), h.end() - 1);
        std::reverse(s.begin(), s.end());
    }
    return out;
}
void Bag(uint32_t *px, int n, double beat, double up, double spread) { // (n: ticks since the button was pressed; up: dots higher than it hangs)
    constexpr double kHigh_ = 112, kHalf = 24.5, kStrap = 27, kMid = 0.54, kEye = -14, kFar = 380;
    const double kAcross = On(424, 332);
    constexpr int kLinks = 11, kLast = static_cast<int>(std::size(kBag));
    int i = std::max(0, n - kBagFrom);
    i = i < kLast ? i : kLast - kBagLoop + (i - kLast) % kBagLoop;
    const int16_t *s = kBag[i];
    const V3 lift{0, -up, 0}, x = V3{s[0] / 50.0, s[1] / 50.0, s[2] / 50.0} + lift, hub = V3{s[12] / 50.0, s[13] / 50.0, s[14] / 50.0} + lift;
    double M[9];
    for (int k = 0; k < 9; k++) {
        M[k] = s[3 + k] / 16000.0;
    }
    const auto turn = [&](const V3 &v) { return V3{M[0] * v.x + M[1] * v.y + M[2] * v.z, M[3] * v.x + M[4] * v.y + M[5] * v.z, M[6] * v.x + M[7] * v.y + M[8] * v.z}; };
    const auto cam = [&](const V3 &v) {
        const double k = kFar / (kFar - v.z);
        return Spot{kAcross + v.x * k * kDot, kEye + (v.y - kEye) * k};
    };
    const auto girth = [](double v) {
        static constexpr double kShape[][2] = {{0, .86}, {.012, .94}, {.035, 1}, {.3, 1.01}, {.62, 1.035}, {.86, 1}, {.92, .95}, {.965, .84}, {1, .62}};
        for (size_t k = 1; k < std::size(kShape); k++) {
            if (v <= kShape[k][0]) {
                return kShape[k - 1][1] + (kShape[k][1] - kShape[k - 1][1]) * (v - kShape[k - 1][0]) / (kShape[k][0] - kShape[k - 1][0]);
            }
        }
        return 0.62;
    };
    const auto at = [&](double v, double a) { return turn({kHalf * girth(v) * std::cos(a), (v - kMid) * kHigh_, kHalf * girth(v) * std::sin(a)}) + x; };
    const auto front = [&](double v, double a) {
        const double slope = (girth(std::min(1.0, v + .01)) - girth(std::max(0.0, v - .01))) * kHalf / (.02 * kHigh_);
        return (V3{0, kEye, kFar} - at(v, a)).Dot(turn({std::cos(a), -slope, std::sin(a)})) > 0;
    };
    Shape points;
    for (int k = 0; k <= 40; k++) {
        for (int a = 0; a < 48; a++) {
            points.push_back(cam(at(k / 40.0, a * kPi / 24)));
        }
    }
    const Paper p{px};
    const Shape hull = Hull(points);
    const Spot ring = cam(hub);
    std::vector<Spot> chain;
    for (int k = 0; k <= kLinks; k++) {
        chain.push_back(cam(V3{s[15 + k * 3] / 50.0, s[16 + k * 3] / 50.0, s[17 + k * 3] / 50.0} + lift));
    }
    if (spread > 0) { // (the grey dots, measured from the bag's outline anew in every picture)
        points.push_back(ring);
        const Shape round = Hull(points);
        const auto far = [](double x, double y, const Spot &a, const Spot &b) {
            const double ax = a.x / kDot, vx = b.x / kDot - ax, vy = b.y - a.y, k = Clamp(((x - ax) * vx + (y - a.y) * vy) / std::max(1e-9, vx * vx + vy * vy));
            return std::hypot(x - ax - k * vx, y - a.y - k * vy);
        };
        for (int b = -28; b <= 28; b++) {
            for (int a = -26; a <= 26; a++) {
                const double X = kAcross + a * 8 + (b & 1) * 4, Y = 108 + b * 6, u = X / kDot;
                if (X <= On(280, 290) || X > kWide + 4 || Y <= -4 || Y > kHigh + 3) {
                    continue;
                }
                double best = 1e9, clear = 1e9;
                bool in = true;
                for (size_t k = 0; k < round.size(); k++) {
                    const Spot &c = round[k], &d = round[(k + 1) % round.size()];
                    best = std::min(best, far(u, Y, c, d));
                    in = in && (d.x - c.x) / kDot * (Y - c.y) - (d.y - c.y) * (u - c.x / kDot) >= 0;
                }
                for (int k = 0; k < kLinks; k++) {
                    clear = std::min(clear, far(u, Y, chain[k], chain[k + 1]));
                }
                const double q = best - 5;
                if (!in && q >= 0 && q <= kReach * spread && clear >= 5) {
                    PrintDot(p, X, Y, q, BeatOut(beat), q < 1.2 ? 3 : q < 2.5 ? 2 : 0);
                }
            }
        }
    }
    const auto ribbon = [&](int k, Rgb c) { // (a strap from the ring to the rim, hanging in a curve while it is loose)
        const double a = kPi / 4 + k * kPi / 2;
        const V3 A = at(0, a - .13), B = at(0, a + .13), d = (A + B) * 0.5 - hub;
        const double l = std::sqrt(d.Dot(d)), whole = std::hypot(kHalf * .86, kStrap), sag = std::sqrt(std::max(0.0, whole * whole - l * l)) * .45;
        Shape q(18);
        for (int j = 0; j <= 8; j++) {
            const double t = j / 8.0;
            const V3 drop{0, 4 * t * (1 - t) * sag, 0};
            q[j] = cam(hub + (A - hub) * t + drop);
            q[17 - j] = cam(hub + (B - hub) * t + drop);
        }
        p.Fill(q, c);
    };
    const auto near = [&](int k) { return turn({std::cos(kPi / 4 + k * kPi / 2), 0, std::sin(kPi / 4 + k * kPi / 2)}).z > 0; };
    for (int k = 0; k < 4; k++) {
        if (!near(k)) {
            ribbon(k, {150, 147, 140});
        }
    }
    static std::vector<uint32_t> shape;
    static std::vector<uint8_t> body;
    shape.assign(static_cast<size_t>(kWide) * kHigh, 0);
    body.resize(shape.size());
    Paper{shape.data()}.Fill(hull, kInk);
    for (size_t k = 0; k < body.size(); k++) {
        body[k] = shape[k] != 0;
    }
    const Paper q{px, &body};
    q.Box(0, 0, kWide, kHigh, kPaper);
    const auto wire = [&](auto place, int steps, bool side, Rgb c) { // (place: how far along -> down, round)
        std::pair<double, double> u = place(0);
        bool fu = front(u.first, u.second);
        for (int k = 1; k <= steps; k++) {
            const std::pair<double, double> v = place(k);
            const bool fv = front(v.first, v.second);
            if ((fu && fv) == side) {
                q.Line(cam(at(u.first, u.second)), cam(at(v.first, v.second)), c);
            }
            u = v, fu = fv;
        }
    };
    const auto rings = [&](bool side, Rgb c) {
        for (const double v : {.2, .29, .38, .47, .56, .65, .74, .93, 1.0}) {
            if (!side || v < 1) {
                wire([v](int k) { return std::pair{v, k * kPi / 24}; }, 48, side, c);
            }
        }
    };
    const auto spokes = [&](bool side, Rgb c) {
        for (int a = 0; a < 16; a++) {
            wire([a](int k) { return std::pair{k / 30.0, a * kPi / 8}; }, 30, side, c);
        }
    };
    const auto patch = [&](double v0, double v1, double a0, double a1, Rgb c, int steps) { // (a piece of the leather in one flat colour, only where it faces us)
        for (int k = 0; k < steps; k++) {
            const double a = a0 + (a1 - a0) * k / steps, b = a0 + (a1 - a0) * (k + 1) / steps;
            if (front((v0 + v1) / 2, (a + b) / 2)) {
                q.Fill({cam(at(v0, a)), cam(at(v0, b)), cam(at(v1, b)), cam(at(v1, a))}, c);
            }
        }
    };
    rings(false, kBack);
    spokes(false, kBack);
    patch(.47, .56, 0, 2 * kPi, kSoft, 48); // (tape round the middle)
    spokes(true, kGrid);
    rings(true, kGrid);
    for (int k = 0; k < 4; k++) {
        patch(0, .27, kPi / 4 + k * kPi / 2 - .13, kPi / 4 + k * kPi / 2 + .13, kInk, 3);
    }
    patch(.075, .125, 0, 2 * kPi, kInk, 48);
    patch(.83, .88, 0, 2 * kPi, kInk, 48);
    for (int k = 0; k < 48; k++) {
        q.Line(cam(at(0, k * kPi / 24)), cam(at(0, (k + 1) * kPi / 24)), kInk);
    }
    const auto in = [&](int X, int Y) { return X >= 0 && Y >= 0 && X < kWide && Y < kHigh ? body[static_cast<size_t>(Y) * kWide + X] : uint8_t{Y < 0}; };
    for (int Y = 0; Y < kHigh; Y++) { // (its outline)
        for (int X = 0; X < kWide; X++) {
            if (in(X, Y) && !(in(X, Y - 1) && in(X, Y + 1) && in(X - 1, Y) && in(X + 1, Y) && in(X - 2, Y) && in(X + 2, Y))) {
                q.Dot(X, Y, Pack(kInk));
            }
        }
    }
    for (int k = 0; k < 4; k++) {
        if (near(k)) {
            ribbon(k, kInk);
        }
    }
    for (int k = 0; k < kLinks; k++) { // (the chain: a link flat to us, a link on its edge)
        const Spot A = chain[k], B = chain[k + 1];
        if (std::max(A.y, B.y) < -6) {
            continue;
        }
        const double l = std::hypot(B.x - A.x, B.y - A.y) + 1e-6, ux = (B.x - A.x) / l, uy = (B.y - A.y) / l, ox = -uy * 2.1, oy = ux * 1.7;
        if (k % 2) {
            p.Line({A.x - ux, A.y - uy}, {B.x + ux, B.y + uy}, kInk, std::fabs(uy) > .7 ? 2 : 1);
        } else {
            const Shape link = {{A.x - ux, A.y - uy}, {A.x + ux * 1.2 + ox, A.y + uy * 1.2 + oy}, {B.x - ux * 1.2 + ox, B.y - uy * 1.2 + oy}, {B.x + ux, B.y + uy}, {B.x - ux * 1.2 - ox, B.y - uy * 1.2 - oy}, {A.x + ux * 1.2 - ox, A.y + uy * 1.2 - oy}};
            for (size_t j = 0; j < link.size(); j++) {
                p.Line(link[j], link[(j + 1) % link.size()], kInk);
            }
        }
    }
    p.Round(ring.x - 4, ring.y - 3, ring.x + 4, ring.y + 3, kInk);
    p.Round(ring.x - 1, ring.y - 1, ring.x + 1, ring.y + 1, kPaper);
}

// The program begins on the first beat of its music, and every step of it falls on a beat (the user: "time it with the launch animations"): the globe grows from the first,
// without a sound (a square and a blip before it: "i dont like"), the buttons strike on the third and its two quarters, the cog on the fourth, the name's band on the next bar's first
// Only the band has a sound (the buttons' clicks: "too harsh get rid of them dont replace", the user)
constexpr double kStep = 3600 / 134.9; // (ticks to a beat: the loop's tempo)
constexpr double kBorn = 4 * kStep + 5; // (how long all of it takes)
struct Struck {
    double at;
    Sound sound;
    int take;
};
constexpr Struck kStruck[] = {{4 * kStep, Sound::Land, 0}}; // (its buttons come in without a sound: tried twice, the user wants none)
bool g_ringed = false; // (character select is come to from World Tour: its ring of dots stands there already)
constexpr double kSpun = 136, kRest = -50.5; // (how long the first spin takes to die away; the longitude the globe sways about, for the first country)
double There(int country) { // (the turn that brings a country to where the first one lies: left of the middle)
    return -(kCountries[country].lon - kCountries[0].lon + kRest);
}
double Whirl(double t) { // (softly up to speed in 14 ticks, then a long, even dying away)
    static const std::array<double, 137> sum = [] {
        std::array<double, 137> v{};
        for (int i = 0; i < 136; i++) {
            v[i + 1] = v[i] + (i < 14 ? Ease(i / 14.0) : std::pow(1 - (i - 14) / 122.0, 3));
        }
        for (double &q : v) {
            q /= v[136];
        }
        return v;
    }();
    const double at = std::clamp(t, 0.0, 135.999);
    const int i = static_cast<int>(at);
    return t >= 136 ? 1 : sum[i] + (sum[i + 1] - sum[i]) * (at - i);
}
double Glide(double t, double takes) { // (off softly but at once, a long settling)
    return t <= 0 ? 0 : Quick(t / takes) * std::min(1.0, 0.25 + t / 14);
}
constexpr const char *kMainWords[] = {"WORLD TOUR", "ARCADE", "TRAINING"};
int Rest(int i) { // (how long a bar is; Options is a short box at the very bottom)
    return i == 3 ? 40 : 148;
}
int Pull(int i) { // (how much further out it goes when chosen)
    return i == 3 ? 8 : 24;
}
} // namespace

Noise SoundOf(Heard what) {
    const Sound sound = what.sound;
    struct Clip {
        Sound sound;
        std::vector<int16_t> samples;
    };
    static const std::vector<Clip> clips = [] {
        std::vector<Clip> out;
        std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())).parent_path() / "solo_sounds.bin", std::ios::binary);
        char magic[4] = {};
        uint32_t count = 0;
        in.read(magic, 4);
        in.read(reinterpret_cast<char *>(&count), 4);
        for (uint32_t i = 0; in && !memcmp(magic, "SSND", 4) && i < std::min(count, 64u); i++) {
            uint32_t head[2] = {};
            in.read(reinterpret_cast<char *>(head), 8);
            if (!in || head[1] > 480000) {
                break;
            }
            Clip c{static_cast<Sound>(head[0]), std::vector<int16_t>(head[1] * size_t{2})};
            in.read(reinterpret_cast<char *>(c.samples.data()), static_cast<std::streamsize>(c.samples.size() * 2));
            if (in) {
                out.push_back(std::move(c));
            }
        }
        return out;
    }();
    static std::array<unsigned, 16> turn{};
    std::vector<const Clip *> takes;
    for (const Clip &c : clips) {
        if (c.sound == sound) {
            takes.push_back(&c);
        }
    }
    if (takes.empty()) {
        return {};
    }
    const Clip &c = *takes[(what.take >= 0 ? static_cast<unsigned>(what.take) : turn[static_cast<size_t>(sound)]++) % takes.size()];
    return {c.samples.data(), c.samples.size() / 2};
}

std::string Show::StageName(int index) {
    return VenueOf(cps3recomp::kSoloStages[index].stage).name;
}
std::string Show::StageHelp(int index) {
    const Venue &v = VenueOf(cps3recomp::kSoloStages[index].stage);
    if (!v.stage) {
        return "A different place every time.";
    }
    const std::string where = v.country >= 0 ? kCountries[v.country].name : "", what = where.empty() || !*v.time ? where + v.time : where + ", " + v.time;
    return (what.empty() ? "" : what + (what.back() == '.' ? " " : ". ")) + "The place changes nothing but what you see and hear.";
}

// ---- Time ----
double Show::At(const Move &m) const {
    const double t = Since(m.began);
    return m.from + (m.to - m.from) * (m.kind == 2 ? Whirl(t) : m.kind == 1 ? Glide(t, m.takes) : Ease(t / m.takes));
}
double Rolled(double t) { // (the beginning: how much of its way the globe has gone. In 48 ticks, there on the fourth beat: the speed the user liked; a slower one, over 90, was tried)
    return Ease((t - 3 * kStep + 48) / 48);
}
Show::Ball Show::BallNow() const {
    if (const double t = Since(m_born); t < 4 * kStep) { // (it grows in the middle and, still growing, rolls off to its place, along a curve: first aside, then down)
        const double r = 76 * Quick(t / 40), k = Rolled(t), down = std::pow(k, 1.6);
        return {kWide / 2 + (m_home.x - kWide / 2) * k, 112 + (m_home.y - 112) * down, r + (m_home.r - r) * k};
    }
    const double k = Glide(Since(m_ballBegan), m_ballTakes), aside = At(m_aside);
    return {m_ballFrom.x + (m_ballTo.x - m_ballFrom.x) * k + 290 * aside, m_ballFrom.y + (m_ballTo.y - m_ballFrom.y) * k + 30 * aside, m_ballFrom.r + (m_ballTo.r - m_ballFrom.r) * k};
}
void Show::BallTo(Ball to, double wait, double takes) {
    m_ballFrom = BallNow();
    m_ballTo = to, m_ballBegan = static_cast<double>(m_now) + wait, m_ballTakes = takes;
}
double Show::Sway() const {
    return 10 * std::sin(2 * kPi * (Since(m_tourGo) - kSpun) / 540);
}
double Show::LonNow() const { // (degrees)
    const double born = 1 - Clamp(Since(m_born) / kBorn);
    return m_touring ? At(m_turn) + Sway() - 15 * At(m_lean) : m_lon + 0.15 * Since(m_lonAt) + 137.5 * At(m_aside) - 440 * born * born;
}
double Show::SolidNow() const {
    const double t = std::max(0.0, Since(m_solidAt));
    return m_solidUp ? std::min(1.0, m_solidFrom + t / 100) : std::max(0.0, m_solidFrom - t / 30);
}
bool Show::Tick(uint64_t now) {
    uint64_t steps = m_started ? now - m_clock : 1;
    m_clock = now;
    m_started = true;
    if (m_music >= 0) { // (where the music is, less the steps now taken)
        m_beat = m_music * kBeat - static_cast<double>(std::min<uint64_t>(steps, 600));
    }
    if (const double t = Since(m_born) + static_cast<double>(steps); m_music >= 0 && m_bornSaid < std::size(kStruck) && Since(m_opened) < kBorn + 60) { // (the beginning keeps to the music, which is heard a little after it is begun)
        // (more than 1.5 ticks off: at once; less: little by little)
        const double off = t - m_music * 4 * kStep, by = std::fabs(off) > 1.5 ? off : off * .15 * std::min(1.0, m_music * 20);
        m_born += by;
        m_busy += by;
    }
    for (steps = std::min<uint64_t>(steps, 600); steps; steps--) {
        m_now++;
        const double t = static_cast<double>(m_now);
        m_beat += 1 + (t > m_beatFrom && t <= m_beatTo ? m_beatFix : 0);
        if (!m_off && t >= m_blinkEnd) {
            Off();
        }
        const auto run = [](double &n, bool in, double most, double back) { n = in ? std::min(most, n + 1) : std::max(24.0, n - back); };
        run(m_chrome, m_scene != Page::Main && m_off, 60, 2);
        run(m_cog, m_scene == Page::Options && m_off, 100, 4);
        run(m_bag, m_scene == Page::Training && m_off, 84, 4);
        m_cogGo = m_cog > 24 ? m_cogGo + 1 : 0;
        m_bagGo = m_bag > 24 ? m_bagGo + 1 : 24;
        Listen();
        m_fresh = true;
    }
    return m_fresh;
}

void Show::Listen() {
    const double now = static_cast<double>(m_now);
    // (a tick ahead: a sound given now is heard one to two of the card's blocks of 11 ms later than the music it is timed by)
    while (m_bornSaid < std::size(kStruck) && Since(m_born) >= kStruck[m_bornSaid].at - 1) {
        Say(kStruck[m_bornSaid].sound, kStruck[m_bornSaid].take);
        m_bornSaid++;
    }
    // (a tick for every tooth of the cog, never closer than 4 ticks, so slower and slower as it settles)
    if (m_scene == Page::Options && m_cog > 28 && m_cogGo < 100) {
        const double go = std::max(0.0, m_cogGo - 2), mark = std::floor((5.2 * Quick(go / 110) + go * .004) / (kPi / 4));
        if (mark != m_lastMark && now - m_lastTick >= 4) {
            Say(Sound::Cog);
            m_lastTick = now;
        }
        m_lastMark = mark;
    }
    if (m_touring && !m_greeted && (Since(m_tourGo) == 113 || Since(m_tourGo) == 121)) { // (blip, blip: only for this first one, the user)
        Say(Sound::Dot);
    }
    if (m_mapsOpen && Since(m_mapsAt) == 8) { // (the city opens)
        Say(Sound::Slide);
    }
    if (m_scene == Page::Training && m_bagGo == 40) { // (its sound is made to its fall: sounds.py)
        Say(Sound::Chain);
    }
}

// ---- What happens ----
void Show::Open() {
    const uint64_t now = m_now, clock = m_clock;
    const bool started = m_started;
    const double beat = m_beat;
    const int country = m_country;
    std::array<int, 16> maps;
    std::copy(std::begin(m_maps), std::end(m_maps), maps.begin());
    *this = Show{};
    m_now = now, m_clock = clock, m_started = started, m_beat = beat, m_country = country;
    std::copy(maps.begin(), maps.end(), m_maps);
    m_lonAt = static_cast<double>(now);
    g_ringed = false;
    if (!started) { // (the program just begun: it puts itself together)
        m_born = m_opened = static_cast<double>(now);
        m_bornSaid = 0;
        Wait(m_born + kBorn, true);
        return;
    }
    m_chrome = 56; // (its buttons and the band slide in)
    Wait(static_cast<double>(now) + 16, true);
}
void Show::Go(Page page, int button) {
    const double now = static_cast<double>(m_now);
    const bool toured = m_touring;
    const Page scene = page == Page::Sparring || page == Page::Practice || page == Page::Trials ? Page::Training : page == Page::Quit && m_scene == Page::Options ? Page::Options : page;
    // what was there leaves
    m_old = m_rows, m_oldFrom = std::min(Since(m_rowsIn), 34.0), m_oldAt = now, m_oldRow = m_at;
    m_oldList = m_page != Page::Main && m_page != Page::Training && m_page != Page::Tour;
    m_rows.clear();
    m_oldNamed = m_page == Page::Options;
    m_oldTitle = m_title, m_oldTitleFrom = Quick(Since(m_headIn) / 24), m_headOut = now;
    m_title = page == Page::Main || page == Page::Arcade ? "" : page == Page::Tour ? "STAGE" : page == Page::Quit ? "GAME" : page == Page::Options ? "" : page == Page::Training ? "TRAINING" : page == Page::Sparring ? "SPARRING" : page == Page::Trials ? "DRILLS" : "PRACTICE";
    if (m_page == Page::Training) {
        m_barsOut = now, m_barsHot = scene == Page::Training ? button : -1;
    }
    m_fired = -99, m_newPage = true;
    double wait = 0; // (the pressed one blinks)
    if (scene == Page::Main) {
        if (m_touring) {
            m_lon = LonNow(), m_lonAt = now;
            m_solidFrom = SolidNow(), m_solidAt = now, m_solidUp = false;
            LineTo(-1, 0);
            if (m_mapsOpen) {
                m_mapsOpen = false, m_mapsShut = now;
            }
            m_touring = false;
            m_lean = {};
            BallTo(m_home, 0, 46);
        }
        m_aside = {At(m_aside), 0, now, 18, 0};
        m_off = true;
    } else if (m_scene == Page::Main) {
        m_button = button;
        wait = button >= 0 ? 24 : 0;
        m_off = false;
    } else if (page == Page::Sparring || page == Page::Practice || page == Page::Trials) {
        wait = 24;
    }
    if (page == Page::Tour && m_scene == Page::Main && wait > 0 && m_music >= 0) { // (it blinks a little shorter or longer, so that the first country's blip falls on a beat: four to a bar)
        constexpr double kFaster = kBeat / 60.0 / (4 * 60 / 134.9); // (the pulse goes on so much a tick: the loop's tempo)
        const double off = std::fmod(m_beat + (13 + 113) * kFaster, kBeat / 4.0);
        wait = Round(13 + (off > 0 ? kBeat / 4.0 - off : 0) / kFaster);
    }
    m_blinkEnd = now + wait;
    const bool deeper = m_scene != Page::Main && scene == m_scene;
    m_headIn = m_blinkEnd + (page == Page::Tour ? 38 : deeper ? 10 : 20);
    m_rowsIn = m_blinkEnd + (deeper ? 14 : 34);
    if (page == Page::Training) {
        m_barsIn = m_rowsIn;
        m_barsHot = -1;
    }
    m_page = page, m_scene = scene;
    // (until it has all come in: from Tour the globe comes back; World Tour until its first country's name stands; the last row, or the second bar)
    const double takes = scene == Page::Main ? (toured ? 46 : 20) : page == Page::Tour ? wait + 158 : page == Page::Training ? m_barsIn - now + 22 : 0;
    Wait(now + takes, true);
    if (!m_off && wait == 0) {
        Off();
    }
}
void Show::Off() { // (the blink is over: everything goes)
    const double now = static_cast<double>(m_now);
    m_off = true;
    if (m_scene == Page::Options || m_scene == Page::Training || m_scene == Page::Arcade) {
        m_aside = {At(m_aside), 1, now, 30, 0};
    } else if (m_scene == Page::Tour) {
        const Ball from = BallNow();
        const double lon = LonNow();
        m_aside = {};
        m_ballFrom = from, m_ballTo = {On(256.0, 270.0), 112, 70}, m_ballBegan = now, m_ballTakes = 62;
        m_tourGo = now, m_touring = true, m_lean = {};
        const double base = lon - Sway();
        double way = std::fmod(There(m_country) - base, 360);
        way += way < 0 ? 360 : 0;
        way += way < 180 ? 360 : 0;
        m_turn = {base, base + way, now, kSpun, 2};
        m_solidFrom = SolidNow(), m_solidAt = now + 16, m_solidUp = true;
        m_greeted = false;
        // (the beat led there so that one falls on the first country's blip)
        const double fix = std::remainder(-(std::fmod(m_beat, kBeat) + 113), static_cast<double>(kBeat));
        m_beatFix = m_music >= 0 ? 0 : fix / 113, m_beatFrom = now, m_beatTo = now + 113;
        m_call = {m_country, now + 144};
        m_oldCall = {};
    }
}
void Show::Rows(std::vector<Line> rows, int at) {
    const double now = static_cast<double>(m_now);
    int &chosen = m_page == Page::Main ? m_mainAt : m_at, &was = m_page == Page::Main ? m_mainWas : m_was;
    double &moved = m_page == Page::Main ? m_mainMoved : m_moved;
    if (m_newPage) {
        if (m_page == Page::Options || m_page == Page::Sparring || m_page == Page::Practice || m_page == Page::Trials || m_page == Page::Quit) {
            Wait(m_rowsIn + 3 * static_cast<double>(rows.size() - 1) + 16, true);
        }
        was = m_page == Page::Main ? was : -1;
        moved = chosen == at && m_page == Page::Main ? moved : -99;
        chosen = at;
    } else if (chosen != at) {
        was = chosen, chosen = at, moved = now;
        Wait(now + (m_page == Page::Main || m_page == Page::Training ? 7 : 6), false);
    }
    m_newPage = false;
    m_rows = std::move(rows);
    m_fresh = true;
}
void Show::Nudge(int way) {
    m_way = way, m_nudged = static_cast<double>(m_now);
    Wait(m_nudged + 6, false);
}
void Show::Leave() {
    Fire();
    m_leaves = static_cast<double>(m_now) + 22;
    Wait(static_cast<double>(m_now) + kLeaves + 60, true);
}
void Show::Fire() {
    m_fired = static_cast<double>(m_now);
}
void Show::LineTo(int country, double when) { // (the name there now runs back into its dot first, quickly)
    if (m_call.country >= 0 && Since(m_call.when) > 0) {
        m_oldCall = m_call, m_callHad = std::min(14.0, Since(m_call.when)), m_callCut = static_cast<double>(m_now);
    }
    m_call = {country, when};
}
void Show::Turn(int across, int down) {
    if (!m_touring) {
        return;
    }
    const Country &here = kCountries[m_country];
    int to = -1;
    double best = 1e9;
    for (int k = 0; k < kNations; k++) {
        if (k == m_country || !HasMap(k)) {
            continue;
        }
        double far; // (left and right: the next one round the world; up and down: the nearest further north or south)
        if (across) {
            far = std::fmod((kCountries[k].lon - here.lon) * across + 720, 360);
        } else {
            const double north = (kCountries[k].lat - here.lat) * -down;
            far = north < 5 ? 1e9 : north + std::fabs(Wrap(kCountries[k].lon - here.lon));
        }
        if (far < best) {
            best = far, to = k;
        }
    }
    if (to < 0) {
        return;
    }
    const double now = static_cast<double>(m_now), from = At(m_turn), way = Wrap(There(to) - from), takes = Quickly(way);
    m_turn = {from, from + way, now, takes, Since(m_turn.began) < m_turn.takes ? 1 : 0};
    m_country = to;
    m_greeted = true;
    Say(Sound::Move); // (the turning itself is silent: the user)
    LineTo(to, now + takes - 10);
    Wait(now + takes + 4, false); // (its name there)
}
void Show::OpenMaps() {
    const double now = static_cast<double>(m_now);
    if (Since(m_turn.began) < m_turn.takes) { // (still turning: there quickly)
        const double from = At(m_turn), way = Wrap(There(m_country) - from);
        m_turn = {from, from + way, now, Quickly(way), 1};
    }
    m_greeted = true;
    LineTo(-1, 0);
    m_mapsOpen = true, m_mapsAt = now, m_map = m_maps[m_country], m_mapSlid = -99;
    Wait(now + 36, true);
}
void Show::ShutMaps() {
    const double now = static_cast<double>(m_now);
    m_mapsOpen = false, m_mapsShut = now;
    LineTo(m_country, now + 18);
    Wait(now + 32, true);
}
void Show::Slide(int by) {
    const int n = static_cast<int>(MapsOf(m_country).size());
    if (n > 1) {
        m_mapWas = m_map, m_map = (m_map + by + n) % n, m_mapWay = by, m_mapSlid = static_cast<double>(m_now);
        m_maps[m_country] = m_map;
        const auto maps = MapsOf(m_country);
        const bool near = Together(maps[static_cast<size_t>(m_map)], maps[static_cast<size_t>(m_mapWas)]);
        Wait(m_mapSlid + (near ? 9 : 16), false);
        Say(near ? Sound::Move : Sound::Slide);
    }
}
void Show::Begin(int fight) {
    m_country = CountryOf(fight);
    const auto maps = MapsOf(m_country);
    m_maps[m_country] = static_cast<int>(std::find(maps.begin(), maps.end(), fight) - maps.begin());
}
int Show::Fight() const {
    return MapsOf(m_country)[static_cast<size_t>(m_map)];
}

// ---- The pictures ----
void Show::Globe() {
    const Paper p{m_px.data()};
    Ball b = BallNow();
    if (b.r < 4) { // (the program just begun: it grows out of nothing)
        return;
    }
    Halo(p, b.x, b.y, b.r, m_beat, Clamp((Since(m_born) - 3 * kStep) / 24)); // (no dots before it is in its place: the user)
    b.r *= 1 - At(m_shrink); // (its dots stay)
    if (At(m_aside) >= 1 || b.r < 4) {
        return;
    }
    const Turned at{b.x, b.y, b.r, LonNow() * kPi / 180};
    const double solid = SolidNow(), w = b.r * kDot;
    p.Round(b.x - w, b.y - b.r, b.x + w, b.y + b.r, kPaper);
    Meridians(p, at, false, kBack);
    Meridians(p, at, true, kGrid);
    if (solid > 0) {
        Land(m_px.data(), at, solid);
    }
    Coast(p, at);
    p.Round(b.x - w, b.y - b.r, b.x + w, b.y + b.r, kInk, 2);
    for (const Country &c : kCountries) {
        if (const Seen s = at(c.lon, c.lat); b.r > 50 && s.z > .05 + .1 * solid) { // (none while it is small: they looked like a square)
            // (the one chosen is white in a black frame, a little larger; the others orange: the user, 2026-12-28)
            if (m_touring && &c == &kCountries[m_country] && (m_greeted || Since(m_tourGo) >= 113)) {
                p.Box(s.x - 4, s.y - 3, s.x + 4, s.y + 3, kInk);
                p.Box(s.x - 3, s.y - 2, s.x + 3, s.y + 2, {255, 255, 255});
            } else if (HasMap(static_cast<int>(&c - kCountries))) {
                p.Box(s.x - 2, s.y - 1, s.x + 2, s.y + 1, kInk);
                p.Box(s.x - 1, s.y - 1, s.x + 1, s.y + 1, kHot);
            }
        }
    }
}
void Show::Calls() { // (the countries' names on their lines, the pings, the maps)
    const Paper p{m_px.data()};
    const Ball b = BallNow();
    const Turned at{b.x, b.y, b.r, LonNow() * kPi / 180};
    const auto dot = [&](int k) { return at(kCountries[k].lon, kCountries[k].lat); };
    // (a line from the dot to the corner, then along under the name; gives how much of the name is there)
    const auto line = [&](int k, double t, double kx, double far) {
        const double q = std::min(1.0, t / 8), a = std::min(1.0, q / .5), u = std::max(0.0, (q - .5) / .5);
        const Seen s = dot(k);
        if (t <= 0 || s.z <= 0) {
            return 0.0;
        }
        p.Line({s.x, s.y}, {s.x + (kx - s.x) * a, s.y + (76 - s.y) * a}, kHot);
        if (u > 0) {
            p.Box(kx + (far - kx) * u, 75, kx, 76, kHot);
        }
        return Clamp((t - 5) / 9);
    };
    const auto ping = [&](int k, double q) {
        if (const Seen s = dot(k); s.z > 0) {
            p.Frame(s.x - q * kDot, s.y - q, s.x + q * kDot, s.y + q, kHot);
        }
    };
    const auto name = [&](const Call &c, double t) {
        if (c.country >= 0 && t > 0) {
            const std::string word = kCountries[c.country].name;
            const int w = WordsWidth(word);
            const double q = line(c.country, t, 152, 152 - w - 8);
            if (q > 0) {
                Words(p, 146 - w, 60, word, kInk, 999, std::max(1, static_cast<int>(w * q)));
            }
        }
    };
    const double cut = Since(m_callCut), t = Since(m_call.when), beat = std::fmod(m_beat, kBeat);
    if (cut < 7) {
        name(m_oldCall, m_callHad * (1 - cut / 7));
    }
    name(m_call, t);
    if (m_touring && !m_greeted) { // (blip, blip, a rest, and the first line comes up; the user)
        const double n = Since(m_tourGo) - 113;
        // (this first one has a way of its own: four corners close in on it, turning; blip, the square is there; blip, they turn on their
        // points and fly apart)
        if (const Seen s = dot(m_country); s.z > 0 && n >= -14 && n < 24) {
            const double in = Quick((n + 14) / 14), out = Quick((n - 8) / 16);
            const double r = n < 8 ? 44 - 35 * in : 9 + 27 * out, a = (n < 0 ? -(1 - in) * 150 : n < 8 ? 0 : 45 * Quick((n - 8) / 5)) * kPi / 180, arm = n < 8 ? 5 : 5 * (1 - out);
            const Rgb c = n < 8 ? kHot : Mix(kHot, kPaper, Clamp((n - 14) / 10));
            const auto turned = [&](double x, double y) { return Spot{s.x + (x * std::cos(a) - y * std::sin(a)) * kDot, s.y + x * std::sin(a) + y * std::cos(a)}; };
            for (const auto &[i, j] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
                p.Line(turned(i * r, j * r), turned(i * (r - arm), j * r), c, 2);
                p.Line(turned(i * r, j * r), turned(i * r, j * (r - arm)), c, 2);
            }
            if (n >= 0 && n < 14) { // (large as it is struck, small again at once)
                const double q = 3 * (1 - Clamp(std::fmod(n, 8) / 5));
                p.Box(s.x - 4 - q, s.y - 3 - q, s.x + 4 + q, s.y + 3 + q, kInk);
                p.Box(s.x - 3 - q, s.y - 2 - q, s.x + 3 + q, s.y + 2 + q, n < 8 ? kHot : Rgb{255, 255, 255});
            }
        }
    }
    if (m_touring && m_call.country >= 0 && t > 14 && beat < 24 && (m_greeted || Since(m_tourGo) > 330)) {
        ping(m_call.country, 2 + beat / 3);
    }
    if (m_mapsOpen && Since(m_mapsAt) < 9) {
        ping(m_country, 2 + Since(m_mapsAt) * 1.5);
    }
}
// (World Tour: a map was chosen: the page goes black, and the stage comes out of it)
void Dim(std::vector<uint32_t> &px, double k) {
    const uint32_t keep = static_cast<uint32_t>(Round(256 * (1 - Clamp(k))));
    for (uint32_t &c : px) {
        c = 0xFF000000u | ((c & 0xFF00FF) * keep >> 8 & 0xFF00FF) | ((c & 0xFF00) * keep >> 8 & 0xFF00);
    }
}
// The dancing cat (solo_cat.bin beside the portraits, made by assets/solo/ui/cat.py; without it there is none)
struct Dancer {
    int many = 0, w = 0, h = 0, ms = 0;
    std::vector<uint8_t> dots;
};
const Dancer &TheCat() {
    static const Dancer cat = [] {
        Dancer c;
        std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())).parent_path() / "solo_cat.bin", std::ios::binary);
        char mark[4] = {};
        int32_t size[4] = {};
        if (in.read(mark, 4) && !memcmp(mark, "SCAT", 4) && in.read(reinterpret_cast<char *>(size), 16) && size[0] > 0 && size[0] < 1000 && size[1] > 0 && size[1] < 200 && size[2] > 0 && size[2] < 200 && size[3] > 0) {
            c.many = size[0], c.w = size[1], c.h = size[2], c.ms = size[3];
            c.dots.resize(static_cast<size_t>(c.many) * c.w * c.h);
            if (!in.read(reinterpret_cast<char *>(c.dots.data()), static_cast<std::streamsize>(c.dots.size()))) {
                c.dots.clear();
            }
        }
        return c;
    }();
    return cat;
}
void Show::Chrome() { // (the band of the name, the four buttons and the version; they leave, and come back, with m_chrome)
    const Paper p{m_px.data()};
    const double n = m_chrome;
    const bool gone = m_scene != Page::Main && m_off, blink = m_scene != Page::Main && !m_off;
    for (int i = 0; i < 4; i++) {
        const double k = Quick(Since(m_mainMoved) / 7), left = i == m_mainAt ? k : i == m_mainWas ? 1 - k : 0;
        // (the program just begun: they slide in one after another, quickly off and softly there, the first of them there on the third beat, while the globe goes to its place)
        const int end = Round(Rest(i) - Pull(i) * left), y = i == 3 ? 195 : 50 + i * 28;
        const double come = Quick((Since(m_born) - 2 * kStep + 12 - i * 5) / (i == 3 ? 16 : 20));
        const int out = Round(Ease((n - 26 - (3 - i) * 4) / 18) * 180 + (1 - come) * (end + 4));
        const bool hot = i == m_button && (gone || (blink && static_cast<int>(m_now - (m_blinkEnd - 24)) / 4 % 2 == 0));
        if (end <= out) {
            continue;
        }
        const Rgb ground = hot ? kHot : kInk, word = hot ? kInk : Mix(kPaper, kHot, left);
        p.Box(-out, y, end - out, y + 15, ground);
        p.Box(-out, y, end - out - 3, y + 17, ground);
        if (i == 3) {
            const Sprite &cog = kCogs[std::clamp(Round(left * 7), 0, 7)];
            p.Put(cog, (end - cog.w) / 2 + 1 - out, y + 2, word);
        } else {
            Words(p, (end - WordsWidth(kMainWords[i])) / 2 + 1 - out, y + 3, kMainWords[i], word);
        }
        if (i == 0) { // (a small i beside World Tour; on it, what there is to see: the user, 2026-12-28)
            static const std::string kNews[2] = {"(WIP) 11 fighters to fight so far.", "And check out the new 3D map!"};
            constexpr int kNewsWide = 186;
            const int x = Round(Rest(0)) + 8 - out;
            p.Box(x, y + 2, x + 9, y + 14, Mix(kInk, kHot, left)); // (a plain block, the i two dots wide)
            p.Box(x + 4, y + 4, x + 5, y + 5, kPaper);
            p.Box(x + 4, y + 7, x + 5, y + 12, kPaper);
            // (a box unfolds beside it, the words write themselves, and a cat dances on its lower edge, in time with the music; it folds up again quickly)
            const double since0 = Since(m_mainMoved), open = m_scene != Page::Main && m_mainAt == 0 ? 26 - 4 * std::max(0.0, n - 24) : m_mainAt == 0 ? since0 - 3 : m_mainWas == 0 ? 26 - since0 * 3 : 0;
            if (open > 0) {
                const int x0 = x + 17, y0 = y - 1, w = Round(kNewsWide * Quick(open / 10)), h = Round(94 * Quick((open - 5) / 12));
                p.Box(x0, y0, x0 + w, y0 + h, kInk);
                p.Box(x0 + 1, y0 + 1, x0 + w - 1, y0 + h - 1, kPaper);
                for (int line = 0; line < 2 && h > 24; line++) {
                    Tiny(p, x0 + (kNewsWide + 2 - TinyWidth(kNews[line])) / 2, y0 + 7 + line * 10, kNews[line].substr(0, static_cast<size_t>(std::max(0.0, (open - 12) * 2 - line * 10))), kInk);
                }
                if (const Dancer &cat = TheCat(); !cat.dots.empty() && open > 16) {
                    const double beats = std::max(1.0, std::round(cat.ms * 134.9 / 60000)), at = std::fmod(std::max(0.0, m_beat) / kBeat * 4, beats) / beats;
                    const uint8_t *dots = cat.dots.data() + static_cast<size_t>(std::min(cat.many - 1, static_cast<int>(at * cat.many))) * cat.w * cat.h;
                    const int cx = x0 + (kNewsWide + 1 - cat.w) / 2, up = Round(cat.h * Quick((open - 16) / 10));
                    for (int v = 0; v < up; v++) { // (it comes up from behind the edge)
                        for (int u = 0; u < cat.w; u++) {
                            if (const uint8_t d = dots[v * cat.w + u]) {
                                static constexpr Rgb kFur[4] = {{252, 252, 250}, {206, 202, 192}, {140, 138, 132}, kInk};
                                p.Dot(cx + u, y0 + h - up + v, Pack(kFur[(d - 1) & 3]));
                            }
                        }
                    }
                }
            }
        }
    }
    const double born = Since(m_born);
    // (the program just begun: it falls, faster and faster, onto its line, and is stopped dead by it; three dots of give)
    const double fell = Clamp((born - 4 * kStep + 11) / 11), give = born >= 4 * kStep ? 3 * (1 - Quick((born - 4 * kStep) / 9)) : 0;
    const int down = Round(Ease((n - 26) / 26) * 34 + (1 - fell * fell * fell) * 34 - (n > 26 ? 0 : give));
    const double landed = 4 * kStep;
    if (born < landed && born > 60) { // (its line first, drawn across)
        const double to = kWide * Quick((born - 60) / 24);
        p.Box(0, 31, to, 32, kInk);
        if (to < kWide - 1) {
            p.Box(to - 14, 30, to, 33, kHot);
        }
    }
    if (down < 33) {
        const Sprite &tape = *Find(kTitles, "TAPE");
        p.Box(0, 0, kWide, 30 - down, kPaper);
        for (int x = -static_cast<int>(m_now * tape.w * 2 / 2400 % tape.w); x < kWide; x += tape.w) {
            p.Put(tape, x, -down, kInk);
        }
        if (born >= landed) { // (it glows as it strikes)
            p.Box(0, 31 - down, kWide, (born < landed + 7 ? 33 : 32) - down, born < landed + 7 ? kHot : kInk);
        }
        int x = 50;
        for (const char *c = kVersion; *c; c++) {
            if (born < landed + (c - kVersion)) {
                break;
            }
            if (const Sprite *s = Glyph(kThin, *c)) {
                p.Put(*s, x, kHigh - 22 + down, kInk);
                x += s->w + 1;
            } else {
                x += 4;
            }
        }
    }
}
// The names of pages side by side: a black band along the top, all of them in the big letters, the one shown an orange block ("make the top more readable so
// it's clearer what menu you're on", the user, 2026-12-30). on: the stick is on them; down: how far the band is in, 0 to 1
void Names(const Paper &p, const std::vector<std::string> &names, int at, bool on, double down = 1) {
    const int top = Round((down - 1) * 36), count = static_cast<int>(names.size());
    if (!count) {
        return;
    }
    p.Box(0, top - 40, kWide, top + 33, kInk);
    const auto wide = [&](int gap) {
        int all = 0;
        for (const std::string &name : names) {
            all += WordsWide(name, gap);
        }
        return all;
    };
    const int margin = 10, room = kWide - 2 * margin, tight = wide(2) + count * 10 > room ? 1 : 2, pad = std::clamp((room - wide(tight)) / (2 * count), 1, 14);
    int x = margin + (room - wide(tight) - 2 * pad * count) / 2;
    for (int i = 0; i < count; i++) {
        const std::string &name = names[static_cast<size_t>(i)];
        const int w = WordsWide(name, tight);
        if (i == at) {
            p.Plate(x, top + 8, x + w + 2 * pad - 1, top + 27, kHot);
        }
        Words(p, x + pad, top + 12, name, i == at ? kInk : kPaper, tight == 1 ? 0 : 999);
        x += w + 2 * pad;
    }
    if (on) { // (there is more to both sides)
        p.Triangle(2, top + 17, -1), p.Triangle(kWide - 3, top + 17, 1);
    }
}
void Show::Head() { // (a page's title comes in from the left, the last one's goes out there)
    const Paper p{m_px.data()};
    const auto put = [&](const std::string &title, double k) {
        if (const Sprite *s = title.empty() || k <= 0 ? nullptr : Find(kTitles, title)) {
            p.Put(*s, Round(12 - (1 - k) * (s->w + 24)), 10, kInk);
        }
    };
    put(m_oldTitle, std::max(0.0, m_oldTitleFrom) * (1 - Since(m_headOut) / 8));
    put(m_title, Quick(Since(m_headIn) / 24));
    if (m_page == Page::Options) {
        Names(p, m_names, m_name, m_at == 0, Quick(Since(m_headIn) / 16));
    } else if (m_oldNamed && Since(m_headOut) < 10) {
        Names(p, m_names, m_name, false, 1 - Since(m_headOut) / 10);
    }
}
void Show::Choice() { // (Training's bars, like the main menu's)
    const Paper p{m_px.data()};
    const bool out = m_barsOut > m_barsIn - 40 && m_page != Page::Training;
    if (m_page != Page::Training && !out) {
        return;
    }
    const double go = out ? Quick(Since(std::max(m_barsOut, m_barsHot >= 0 ? m_blinkEnd : 0)) / 14) : 0;
    if (go >= 1) {
        return;
    }
    static constexpr const char *kNames[] = {"SPARRING", "PRACTICE", "DRILLS"}; // (called trials until 2026-12-30, in the code still)
    const int at = m_page == Page::Training ? m_at : m_barsHot;
    for (int i = 0; i < 3; i++) {
        const double k = Quick((Since(m_barsIn) - i * 4) / 18), s = Quick(Since(m_moved) / 7), left = i == at ? (m_page == Page::Training ? s : 1) : i == m_was && m_page == Page::Training ? 1 - s : 0;
        const bool hot = i == m_barsHot && (Since(m_blinkEnd) >= 0 || static_cast<int>(m_now - (m_blinkEnd - 24)) / 4 % 2 == 0);
        const double away = (1 - k) * 170 + go * 190;
        const int end = Round(148 - 24 * left - away);
        if (k > 0 && end > 0) {
            p.Plate(-200, 58 + i * 28, end, 75 + i * 28, hot ? kHot : kInk);
            Words(p, Round((148 - 24 * left) / 2 - WordsWidth(kNames[i]) / 2 - away), 61 + i * 28, kNames[i], hot ? kInk : Mix(kPaper, kHot, left));
        }
    }
}
namespace {
struct Rowed { // (how a list of rows stands and what moves on it: ticks since)
    double t = 0, moved = 99, nudged = 99, fired = 99;
    int way = 0, top = 56, step = 20, middle = 220, wide = 296, room = 96;
    bool now = true, view = false, dark = false; // (dark: on the fight, not on paper: light words)
};
// The pause menus' symbols, beside a row's name (assets/solo/ui/icons.py); without one: nothing
struct Icon {
    const char *name;
    const char *rows[12];
};
constexpr Icon kIcons[] = {
#include "solo_icons.inc"
};
const Icon *IconOf(const std::string &name) {
    const auto it = std::find_if(std::begin(kIcons), std::end(kIcons), [&](const Icon &i) { return name == i.name; });
    return it == std::end(kIcons) ? nullptr : it;
}
void PutIcon(const Paper &p, int x, int y, const Icon &icon) {
    const auto colour = [](char c) {
        switch (c) {
        case 'W': return Rgb{238, 234, 224};
        case '-': return Rgb{172, 169, 160};
        case 'R': return Rgb{236, 58, 46};
        case 'O': return kHot;
        case 'Y': return Rgb{255, 204, 48};
        case 'G': return Rgb{64, 200, 92};
        case 'B': return Rgb{70, 150, 255};
        default: return kInk;
        }
    };
    for (int row = 0; row < 12; row++) {
        for (int column = 0; icon.rows[row][column]; column++) {
            if (icon.rows[row][column] != '.') {
                p.Dot(x + column, y + row, Pack(colour(icon.rows[row][column])));
            }
        }
    }
}
void Rowing(const Paper &p, const std::vector<Line> &rows, int at, const Rowed &o) { // (the rows: the chosen one a button's black bar with its word in orange, a triangle on each side of its value)
    const bool blink = o.now && o.fired < 30 && static_cast<int>(o.fired) / 4 % 2 == 0;
    const bool icons = o.dark && std::any_of(rows.begin(), rows.end(), [](const Line &r) { return IconOf(r.label) != nullptr; });
    for (size_t i = 0; i < rows.size(); i++) {
        const Line &row = rows[i];
        const double k = Quick((o.t - static_cast<double>(i) * 3) / 16);
        if (k <= 0) {
            continue;
        }
        const bool on = static_cast<int>(i) == at;
        const double left = on ? o.now ? Quick(o.moved / 6) : 1 : 0;
        const int dx = Round(-(1 - k) * 330), y = o.top + static_cast<int>(i) * o.step, nudge = on && o.now && o.nudged < 6 ? 3 * o.way : 0;
        int cx = o.middle + dx;
        const Rgb c = on && blink ? kInk : on ? kHot : o.dark ? kPaper : kInk;
        if (on) {
            p.Plate(dx, y, dx + Round(o.wide - 60 + 60 * left), y + 15, blink ? kHot : kInk);
        }
        if (const Icon *icon = icons ? IconOf(row.label) : nullptr) {
            PutIcon(p, 14 + dx + static_cast<int>(4 * left), y + 2, *icon);
        }
        Words(p, (icons ? 36 : 16) + dx + static_cast<int>(4 * left), y + 2, row.label, c, 173);
        int w = 0;
        if (row.level >= 0) {
            for (int b = 0; b < 10; b++) {
                p.Box(cx - 40 + b * 8, y + 3, cx - 35 + b * 8, y + 12, b < row.level ? c : on || o.dark ? Rgb{74, 72, 70} : kPale);
            }
            w = 84;
        } else if (!row.letters.empty()) {
            for (const std::string &q : row.letters) {
                w += std::max(20, WordsWidth(q) + 8);
            }
            int x = cx - w / 2;
            for (size_t q = 0; q < row.letters.size(); q++) {
                const int g = WordsWidth(row.letters[q]), wide = std::max(20, g + 8);
                const bool here = static_cast<int>(q) == row.at;
                if (here) {
                    p.Box(x + 1, y, x + wide - 2, y + 15, c);
                }
                Words(p, x + (wide - g) / 2, y + 2, row.letters[q], here ? (on || o.dark ? kInk : kPaper) : on || o.dark ? Rgb{150, 147, 140} : kGrey);
                x += wide;
            }
        } else if (!row.value.empty()) {
            w = WordsWidth(row.value, o.room);
            cx = std::min(cx, dx + o.wide - 22 - w / 2); // (a long one further left: it and its triangle stay on the bar)
            // (in a fight what is on is green and what is off is grey, so that a page is read at a glance)
            const bool off = row.value == "OFF" || row.value == "NEVER", yes = row.value == "ON" || row.value == "ALWAYS";
            Words(p, cx - w / 2, y + 2, row.value, on || !o.dark ? c : off ? Rgb{150, 147, 140} : yes ? Rgb{64, 200, 92} : c, o.room);
        }
        if (row.sets && on) {
            p.Triangle(cx - w / 2 - 13 + std::min(nudge, 0), y + 8, -1);
            p.Triangle(cx + w / 2 + 12 + std::max(nudge, 0), y + 8, 1);
        }
        if (on && o.now && row.stage >= 0 && o.view && o.t > 12) {
            ShowView(p, 16, 140, 1, cps3recomp::kSoloStages[row.stage].stage ? cps3recomp::kSoloStages[row.stage].stage : -1, o.moved - 3);
        }
    }
}
} // namespace
void Show::List(const std::vector<Line> &rows, int at, double t, bool now) {
    const bool roomy = std::any_of(rows.begin(), rows.end(), [](const Line &r) { return WordsWidth(r.label) > 130; }); // (Options: a long name there, so the values further right)
    Rowed o;
    o.t = t, o.moved = Since(m_moved), o.nudged = Since(m_nudged), o.fired = Since(m_fired), o.way = m_way, o.now = now, o.view = true;
    o.step = rows.size() > 7 ? On(19, 18) : 20;
    if (roomy) {
        o.middle = 272, o.wide = 350, o.room = 112;
    }
    if ((now ? m_page == Page::Options : m_oldNamed) && rows.size() > 1) { // (the first is the names at the top)
        o.top = 42, o.step = rows.size() > 10 ? 15 : rows.size() > 9 ? 17 : 19, o.middle = 272, o.wide = 350, o.room = 112;
        Rowing(Paper{m_px.data()}, {rows.begin() + 1, rows.end()}, at - 1, o);
        return;
    }
    Rowing(Paper{m_px.data()}, rows, at, o);
}
// ---- World Tour's cities: the stage at the fight's own size, those who are fought there standing in it, a white line round the chosen one (the user's
// design, 2026-12-31). Left and right go from one to the next, and on to the country's next place
void Show::City() {
    const double opened = Since(m_mapsAt), shut = Since(m_mapsShut), left = Since(m_leaves);
    const double k = m_mapsOpen ? Ease((opened - 8) / 16) : 1 - Ease((shut - 4) / 14);
    if (!m_touring || k <= 0) {
        return;
    }
    static std::vector<uint32_t> page;
    page.assign(m_px.size(), Pack(kInk));
    const Paper p{page.data()};
    const auto maps = MapsOf(m_country);
    const int many = static_cast<int>(maps.size()), fight = maps[static_cast<size_t>(std::min(m_map, many - 1))], was = maps[static_cast<size_t>(std::min(m_mapWas, many - 1))];
    const double since = Since(m_mapSlid), fired = Since(m_fired);
    const Rgb line = fired < 22 && static_cast<int>(fired) / 4 % 2 == 0 ? kHot : Rgb{255, 255, 255};
    if (since < 16 && !Together(fight, was)) { // (the next place pushes this one out)
        const int by = Round((1 - Ease(since / 16)) * kWide) * m_mapWay;
        DrawPlace(p, was, was, 1, by - kWide * m_mapWay, m_now, line);
        DrawPlace(p, fight, fight, 1, by, m_now, line);
    } else {
        DrawPlace(p, fight, Together(fight, was) ? was : fight, Clamp(since / 9), 0, m_now, line);
    }
    const double bars = left >= 0 && left < 200 ? 1 - Clamp(left / 8) : m_mapsOpen ? Quick((opened - 22) / 12) : 1 - Clamp(shut / 5);
    if (many > 1 && !std::all_of(maps.begin(), maps.end(), [&](int one) { return Together(one, fight); }) && bars >= 1) { // (there is another place)
        const double push = since < 7 ? 3 : 0, pulse = std::fmod(m_beat, kBeat) < 10 ? 1 : 0;
        for (const int way : {-1, 1}) {
            const double x = (way < 0 ? 12 : kWide - 13) + way * (pulse + (m_mapWay == way ? push : 0));
            p.Box(way < 0 ? 0 : x - 7, 101, way < 0 ? x + 7 : kWide, 123, kInk); // (on black: seen on every stage)
            p.Triangle(x + way * 2, 112, way);
        }
    }
    const Venue &venue = VenueOf(cps3recomp::kTour[fight].stage);
    const std::string country = kCountries[m_country].name, who = BigName(cps3recomp::kTour[fight].key);
    const int up = Round((1 - bars) * 40), down = Round((1 - bars) * 40);
    p.Box(0, 0 - up, kWide, 37 - up, kInk);
    const bool twice = std::string(venue.name).find(country) != std::string::npos;
    if (!twice) {
        Tiny(p, 12, 7 - up, country, kHot);
    }
    Words(p, 12, (twice ? 12 : 18) - up, venue.name, kPaper);
    p.Box(0, 187 + down, kWide, 187 + down, kHot);
    p.Box(0, 188 + down, kWide, kHigh, kInk);
    Words(p, 12, 193 + down, who, kHot);
    Tiny(p, 12, 211 + down, "WIN. LOSE NO ROUND. KEEP HALF YOUR HEALTH.", kPaper);
    // (it opens out of the country's dot, and shuts into it)
    const Ball b = BallNow();
    const Seen dot = Turned{b.x, b.y, b.r, LonNow() * kPi / 180}(kCountries[m_country].lon, kCountries[m_country].lat);
    const int x0 = Round(dot.x * (1 - k)), x1 = Round(dot.x + (kWide - dot.x) * k), y0 = Round(dot.y * (1 - k)), y1 = Round(dot.y + (kHigh - dot.y) * k);
    for (int y = std::max(0, y0); y < std::min(kHigh, y1); y++) {
        for (int x = std::max(0, x0); x < std::min(kWide, x1); x++) {
            const bool edge = k < 1 && (x < x0 + 2 || x >= x1 - 2 || y < y0 + 2 || y >= y1 - 2);
            m_px[static_cast<size_t>(y) * kWide + x] = edge ? Pack(kHot) : page[static_cast<size_t>(y) * kWide + x];
        }
    }
}
void Show::Picture() {
    if (const Ball home = Home(); home.x != m_home.x) { // (the page has another shape now: chosen in Options, the globe out of sight)
        m_home = m_ballFrom = m_ballTo = home;
    }
    m_px.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    const Paper p{m_px.data()};
    Globe();
    if (m_cog > 24) { // (the cog off the button flies out, grows, spins and slows into a steady slow turning)
        const double k = Ease((m_cog - 26) / 46), go = std::max(0.0, m_cogGo - 2), x = 18 + On(430, 394) * k, y = 204 - 76 * k, r = 9 + On(63, 41) * k;
        if (m_cog > 60) {
            Halo(p, x, y, r + 2, m_beat, Clamp((m_cog - 60) / 40));
        }
        Cog(p, x, y, r, 5.2 * Quick(go / 110) + go * .004, -.55 * k + .12 * std::sin(go / 90) * k);
    }
    if (m_bagGo > kBagFrom && m_bag > 24) {
        const bool leaving = m_scene != Page::Training;
        const double up = leaving ? Ease((84 - m_bag) / 46) * 250 : 0;
        Bag(m_px.data(), static_cast<int>(m_bagGo), m_beat, up, Quick((m_bagGo - kBagTaut) / 34) * (leaving ? Clamp((m_bag - 60) / 24) : 1));
    }
    Calls();
    if (const double t = m_oldFrom - 5 * Since(m_oldAt); t > 0 && !m_old.empty() && m_oldList) { // (under the buttons coming in)
        List(m_old, m_oldRow, t, false);
    }
    Chrome();
    Head();
    Choice();
    if (m_page != Page::Main && m_page != Page::Training && m_page != Page::Tour) {
        List(m_rows, m_at, Since(m_rowsIn), true);
    }
    if (m_page != Page::Main && m_page != Page::Tour && m_at < static_cast<int>(m_rows.size()) && Since(m_rowsIn) > 30) {
        const std::string &help = m_rows[static_cast<size_t>(m_at)].help;
        auto lines = Broken(help, kWide - 28);
        for (int room = kWide - 36; lines.size() == 2; room -= 8) { // (the two of about a length, no word alone)
            const auto closer = Broken(help, room);
            if (closer.size() > 2) {
                break;
            }
            lines = closer;
        }
        for (size_t i = 0; i < lines.size(); i++) {
            Tiny(p, 16, (lines.size() > 1 ? 207 : 209) + static_cast<int>(i) * 8, lines[i], kGrey);
        }
    }
    City();
    if (const double t = Since(m_leaves); t > 12 && t < 200) {
        Dim(m_px, (t - 12) / 16);
    }
    // (the name's band strikes: a shock goes down through all that is under it, a line of dots after another, and dies away; the user's idea, 2026-12-28)
    if (const double t = Since(m_born) - 4 * kStep; t >= 0 && t < 40) {
        static std::vector<uint32_t> was;
        was = m_px;
        for (int y = 34; y < kHigh; y++) {
            const double by = (y - 34) / 16.0, age = t - by; // (16 lines a tick)
            const int off = age <= 0 ? 0 : Round((5 - by * .15) * std::exp(-age / 6.5) * std::sin(age * 2 * kPi / 9.5));
            const int from = std::max(34, y - off);
            if (from != y) {
                std::copy_n(was.begin() + static_cast<ptrdiff_t>(std::min(from, kHigh - 1)) * kWide, kWide, m_px.begin() + static_cast<ptrdiff_t>(y) * kWide);
            }
        }
    }
}
namespace {
std::vector<uint32_t> g_last; // (the menu's picture)
void Sized(const std::vector<uint32_t> &px, uint32_t *pixels, int width, int height) {
    for (int y = 0; y < height; y++) {
        const uint32_t *from = px.data() + static_cast<size_t>(y * kHigh / height) * kWide;
        for (int x = 0; x < width; x++) {
            pixels[static_cast<size_t>(y) * width + x] = from[x * kWide / width];
        }
    }
}
} // namespace
void Show::Draw(uint32_t *pixels, int width, int height) {
    TakeShape();
    if (m_fresh || m_px.size() != static_cast<size_t>(kWide) * kHigh) { // (drawn once a tick, however often it is asked for)
        m_fresh = false;
        Picture();
        g_last = m_px;
    }
    Sized(m_px, pixels, width, height);
}
void TakeShape() {
    kWide = cps3recomp::FeatureSetting("solo_wide") ? kPageWide : 384;
}
void Between(uint32_t *pixels, int width, int height) {
    TakeShape();
    if (g_last.size() != static_cast<size_t>(kWide) * kHigh || g_ringed) {
        g_last.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    }
    if (g_ringed) {
        Halo(Paper{g_last.data()}, On(150, 98), 116, 70, std::max(0.0, cps3recomp::g_solo.beat) * kBeat, 1, kUnderLine);
    }
    Sized(g_last, pixels, width, height);
}

// ---- Over a fight: pause and its pages, the match over ----
namespace {
void Aside(const Paper &p, const std::string &key, double x0, double y0, double y1, double in, Rgb back, double named);
const Sprite *Named(const std::string &key);
}
int Overlaid::Wide(bool moves, bool values, bool roomy) { // (how far the paper reaches, at the picture's bottom)
    return moves ? 420 : roomy ? 340 : values ? 312 : 200;
}
void DrawOverlaid(const Overlaid &o, uint32_t *pixels, int width, int height) {
    TakeShape();
    static std::vector<uint32_t> px;
    px.assign(static_cast<size_t>(kWide) * kHigh, 0); // (nothing: the fight shows, darker)
    const Paper p{px.data()};
    const double go = Quick(o.page / 14);
    // (in a fight: no paper, the fight itself stays there, only darker: "you should feel like you're staying in the gameplay", the user, 2026-12-30. Nothing there moves)
    const bool dark = o.full, full = o.full;
    const Rgb ink = dark ? kPaper : kInk, grey = dark ? Rgb{172, 169, 160} : kGrey;
    const double wide = full ? kWide + 14 : o.from + (o.wide - o.from) * go;
    const auto edge = [&](double y) { return wide + (kHigh - y) * kLean; };
    if (dark) {
        if (const Sprite *s = o.moves.empty() ? nullptr : Named(o.fighter)) {
            p.Plate(kWide - s->w - 30, 8, kWide + 8, 27, kInk);
            p.Put(*s, kWide - s->w - 16, 10, kHot);
        }
    } else if (!o.moves.empty()) { // (the fighter behind the paper's edge)
        p.Fill({{edge(0), 0}, {kWide + 40.0, 0}, {kWide + 40.0, kHigh - 1.0}, {edge(kHigh - 1), kHigh - 1.0}}, kSoft);
        const double x0 = 308 + 112 * (1 - go) + (kHigh - 197) * kLean;
        p.Fill({{-1, 0}, {edge(0), 0}, {edge(kHigh - 1), kHigh - 1.0}, {-1, kHigh - 1.0}}, kPaper);
        if (kWide != kPageWide) { // (the moves need the whole of a 4:3 page: only the fighter's name, at the top)
            if (const Sprite *s = Named(o.fighter)) {
                const int x = Round(kWide - (s->w + 40) * Quick(std::min(o.page - 4, o.turned + 8) / 12));
                p.Fill({{x + 13.0, 8}, {kWide + 40.0, 8}, {kWide + 40.0, 34}, {double(x), 34}}, kInk);
                p.Put(*s, x + 24, 11, kPaper);
            }
        } else Aside(p, o.fighter, x0, 0, 197, Quick(std::min(o.page, o.turned) / 14), kHot, std::min(o.page - 4, o.turned + 8));
    } else {
        p.Fill({{edge(0) + 5, 0}, {edge(0) + 11, 0}, {edge(kHigh - 1) + 11, kHigh - 1.0}, {edge(kHigh - 1) + 5, kHigh - 1.0}}, kHot);
        p.Fill({{-1, 0}, {edge(0) + 3, 0}, {edge(kHigh - 1) + 3, kHigh - 1.0}, {-1, kHigh - 1.0}}, kInk);
        p.Fill({{-1, 0}, {edge(0), 0}, {edge(kHigh - 1), kHigh - 1.0}, {-1, kHigh - 1.0}}, kPaper);
    }
    if (!o.groups.empty()) {
        Names(p, o.groups, o.group, o.at == 0);
    } else if (const Sprite *s = Find(kTitles, o.title)) {
        const double k = Quick((o.page - 2) / 14);
        p.Put(*s, Round(12 - (1 - k) * (s->w + 24)), 10, ink);
        if (!o.result.empty() && o.page > 10) {
            Words(p, s->w + 28, 26, o.result, ink, 999, static_cast<int>((o.page - 10) * 14));
        }
    }
    Rowed r;
    r.dark = dark;
    r.t = o.page * 1.4 - 4, r.moved = o.moved, r.nudged = o.nudged, r.way = o.way;
    r.step = o.rows.size() > 7 ? 17 : 20;
    const bool roomy = o.wide >= 340;
    r.middle = roomy ? 272 : 238, r.wide = roomy ? 350 : o.wide > 240 ? std::min(322, o.wide + 46) : 196, r.room = 112;
    if (o.groups.empty()) {
        Rowing(p, o.rows, o.at, r);
    } else {
        r.top = 42, r.step = o.rows.size() > 10 ? 15 : o.rows.size() > 9 ? 17 : 19;
        Rowing(p, {o.rows.begin() + 1, o.rows.end()}, o.at - 1, r);
    }
    if (!o.words.empty()) { // (what to work on)
        size_t from = 0;
        for (int i = 0, y = 56 + static_cast<int>(o.rows.size()) * r.step + 6; from < o.words.size() && i < 2; i++, y += 11) {
            const size_t end = std::min(o.words.find('\n', from), o.words.size());
            Tiny(p, 16, y, o.words.substr(from, end - from), kInk);
            from = end + 1;
        }
    }
    for (size_t i = 0; i < o.moves.size(); i++) { // (a move: its name; how it is done is put there by who asked for the page)
        const Overlaid::Move &move = o.moves[i];
        const int dx = Round((Quick((o.page * 1.4 - 4 - static_cast<double>(i) * 2) / 14) - 1) * 330);
        if (move.head) {
            Tiny(p, 16 + dx, move.y + 3, move.name, grey);
        } else if (WordsWidth(move.name, 162) <= 162) {
            Words(p, 16 + dx, move.y, move.name, ink, 162);
        } else {
            Tiny(p, 16 + dx, move.y + 2, move.name, ink);
        }
        if (o.input && !move.input.empty()) {
            o.input(px.data(), 186 + dx, move.y, move.input);
        }
    }
    const int high = o.result.empty() ? 27 : 40; // (over the winner's screen: as high as its own bar, whose words are behind)
    const double up = kHigh - high * Quick((o.shown + 1) / 8);
    if (!dark) {
        p.Box(0, up, kWide, kHigh, kInk);
    }
    if (up <= kHigh - high) {
        std::string line;
        int y = kHigh - high + 5;
        for (size_t at = 0; at < o.help.size();) { // (the whole width is theirs)
            const size_t end = std::min(o.help.find_first_of(" \n", at), o.help.size());
            line += (line.empty() ? "" : " ") + o.help.substr(at, end - at);
            const size_t next = end < o.help.size() ? std::min(o.help.find_first_of(" \n", end + 1), o.help.size()) : end;
            if (end == o.help.size() || o.help[end] == '\n' || TinyWidth(line + o.help.substr(end, next - end)) > kWide - 32) {
                Tiny(p, 16, y, line, kPaper);
                line.clear(), y += 10;
            }
            at = end + 1;
        }
    }
    if (dark) {
        // (each word a dot of shadow, so that it is read over anything)
        const std::vector<uint32_t> words = px;
        for (int y = 1; y < kHigh; y++) {
            for (int x = 1; x < kWide; x++) {
                uint32_t &to = px[static_cast<size_t>(y) * kWide + x];
                if (!(to >> 24) && words[static_cast<size_t>(y - 1) * kWide + x - 1] >> 24) {
                    to = Pack(kInk);
                }
            }
        }
        for (int y = 0; y < height; y++) {
            const int row = y * kHigh / height;
            const uint32_t keep = row < 38 || row >= kHigh - high ? 48 : 90; // (of 256: darkest behind the groups and the line at the bottom, where the bars are)
            for (int x = 0; x < width; x++) {
                uint32_t &to = pixels[static_cast<size_t>(y) * width + x];
                const uint32_t c = px[static_cast<size_t>(row) * kWide + x * kWide / width];
                to = c >> 24 ? c : 0xFF000000u | ((to & 0xFF00FF) * keep >> 8 & 0xFF00FF) | ((to & 0xFF00) * keep >> 8 & 0xFF00);
            }
        }
        return;
    }
    const double dim = Clamp((o.shown + 1) / 8);
    const uint32_t keep = static_cast<uint32_t>(Round(256 - 150 * dim));
    for (int y = 0; y < height; y++) {
        const uint32_t *from = px.data() + static_cast<size_t>(y * kHigh / height) * kWide;
        for (int x = 0; x < width; x++) {
            uint32_t &to = pixels[static_cast<size_t>(y) * width + x];
            if (const uint32_t c = from[x * kWide / width]; c >> 24) {
                to = c;
            } else {
                to = 0xFF000000u | ((to & 0xFF00FF) * keep >> 8 & 0xFF00FF) | ((to & 0xFF00) * keep >> 8 & 0xFF00);
            }
        }
    }
}

// ---- A drill, over the fight: the main menu's bars, from the left edge (the user chose it out of three, 2026-12-30) ----
namespace {
constexpr Rgb kPunches{196, 15, 2}, kKicks{47, 107, 176}; // (as the move list has them)
// How a step is done, drawn if there is a paper; where it ends
int Done(const Paper *p, int x, int y, const std::string &text, Rgb ink) {
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        at = end + 1;
        if (word.empty() || word == "+") {
            continue;
        }
        if (std::all_of(word.begin(), word.end(), [](char c) { return c >= '1' && c <= '9'; })) {
            for (const char c : word) {
                const int way = c - '1';
                if (p) {
                    ArrowPixels(way % 3 - 1, 1 - way / 3, [&](int px, int py, bool shadow) { if (!shadow) { p->Dot(x + px, y + 1 + py, Pack(ink)); } });
                }
                x += 11;
            }
            x += 2;
        } else if (word == "P" || word == "K" || (word.size() == 2 && strchr("LMH", word[0]) && strchr("PK", word[1]))) {
            const int wide = std::max(TinyWidth(word) - 1 + 8, 13);
            if (p) {
                static constexpr int kIn[11] = {3, 2, 1, 0, 0, 0, 0, 0, 1, 2, 3};
                for (int row = 0; row < 11; row++) {
                    p->Box(x + kIn[row], y + row, x + wide - 1 - kIn[row], y + row, word.back() == 'P' ? kPunches : kKicks);
                }
                Tiny(*p, x + (wide - TinyWidth(word) + 1) / 2, y + 2, word, {255, 255, 255});
            }
            x += wide + 4;
        } else {
            if (p) {
                Tiny(*p, x, y + 2, word, ink);
            }
            x += TinyWidth(word) + 4;
        }
    }
    return x;
}
} // namespace
void DrawBars(const cps3recomp::SoloBars &o, uint32_t *pixels, int width, int height, std::vector<SDL_Rect> *panels) {
    if ((o.name.empty() && o.note.empty()) || height != kHigh) {
        return;
    }
    const int page = kWide;
    kWide = width; // (on the fight's own dots)
    const Paper p{pixels};
    const auto plate = [&](int x0, int y0, int x1, int y1, Rgb c) {
        p.Plate(x0, y0, x1, y1, c);
        if (panels) {
            panels->push_back({std::max(x0, 0), y0, std::min(x1, width - 1) - std::max(x0, 0) + 1, y1 - y0 + 1});
        }
    };
    const auto in = [&](int n) { return Quick((o.came - n * 4 + 1) / 12.0); }; // (one bar after another)
    int past = 0; // (how far right the steps reach)
    if (!o.name.empty()) {
        const int wide = WordsWidth(o.name) + 18, out = Round((1 - in(0)) * (wide + 4));
        plate(-out, 8, wide - out, 25, kInk); // (at the top: the game's own bars are not shown in a drill)
        Words(p, 9 - out, 11, o.name, kHot);
        for (size_t i = 0; i < o.steps.size(); i++) {
            const bool lit = static_cast<int>(i) < o.at;
            const int y = 29 + static_cast<int>(i) * 18, end = Done(nullptr, 9, 0, o.steps[i], kInk) + 6 + (lit ? 12 : 0), off = Round((1 - in(static_cast<int>(i) + 1)) * (end + 4));
            past = std::max(past, end);
            plate(-off, y, end - off, y + 15, lit ? kHot : kInk);
            Done(&p, 9 - off, y + 2, o.steps[i], lit ? kInk : kPaper);
        }
        // how many in a row, at the other edge: a square for each
        const bool words = !o.side.empty();
        const int room = words ? WordsWidth(o.side) + 18 : o.often * 11 + 14, from = width - room + Round((1 - in(0)) * (room + 4));
        plate(from, 8, width + 4, 25, kInk);
        if (words) {
            Words(p, from + 9, 11, o.side, kHot);
        } else {
            for (int i = 0; i < o.often; i++) {
                p.Box(from + 9 + i * 11, 13, from + 16 + i * 11, 20, i < o.row ? kHot : Rgb{74, 72, 70});
            }
        }
    }
    if (!o.word.empty()) { // (how it went: orange when it was right)
        const int wide = WordsWidth(o.word) + 24, half = Round(wide / 2.0 * Quick((o.told + 1) / 6.0));
        const int x = std::min(std::max(width / 2, past + 8 + wide / 2), width - wide / 2 - 4); // (beside the steps, never on them)
        plate(x - half, 34, x + half, 53, o.good ? kHot : kInk);
        if (o.told >= 4) {
            Words(p, x - WordsWidth(o.word) / 2, 38, o.word, o.good ? kInk : kPaper);
        }
    }
    if (!o.note.empty()) {
        const int wide = TinyWidth(o.note) + 18, x = (width - wide) / 2;
        plate(x, 184, x + wide, 197, kInk);
        Tiny(p, x + 10, 187, o.note, kPaper);
    }
    kWide = page;
}

// ---- Character select: the fighter, the super art, the other side's (runtime/game.h, SoloSelect says what is chosen and for how long) ----
namespace {
// The fighters' portraits and faces, made from the player's own game (solo_portraits.cpp)
struct Portrayed {
    std::string key;
    int w = 0, h = 0;
    std::array<uint32_t, 256> own{}, grey{};
    std::vector<uint8_t> dots;
    std::array<uint32_t, 36 * 27> face{}, greyFace{};
};
uint32_t InGrey(uint32_t c) { // (a colour in our six greys)
    static constexpr Rgb kGreys[] = {kInk, {70, 69, 68}, {124, 122, 117}, {172, 169, 160}, {208, 204, 193}, {228, 224, 213}};
    const double g = ((c & 255) * .3 + (c >> 8 & 255) * .59 + (c >> 16 & 255) * .11) / 255, k = std::pow(Clamp((g - .06) / .84), .8) * 6;
    return Pack(kGreys[std::min(static_cast<int>(k), 5)]);
}
const Portrayed *PortraitOf(const std::string &key) { // (Shin Akuma's: Akuma's; Gill has none in the game)
    static const std::vector<Portrayed> all = [] {
        std::vector<Portrayed> out;
        std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())), std::ios::binary);
        char mark[8] = {};
        uint32_t count = 0;
        if (!in.read(mark, 8) || memcmp(mark, "SOLOFTR2", 8) || !in.read(reinterpret_cast<char *>(&count), 4) || count > 64) {
            return out;
        }
        for (uint32_t i = 0; i < count; i++) {
            Portrayed one;
            char name[9] = {};
            uint16_t size[2] = {};
            if (!in.read(name, 8) || !in.read(reinterpret_cast<char *>(size), 4) || size[0] > 512 || size[1] > 224) {
                break;
            }
            one.key = name, one.w = size[0], one.h = size[1];
            one.dots.resize(static_cast<size_t>(one.w) * one.h);
            if (!in.read(reinterpret_cast<char *>(one.own.data()), 1024) || !in.read(reinterpret_cast<char *>(one.dots.data()), static_cast<std::streamsize>(one.dots.size())) || !in.read(reinterpret_cast<char *>(one.face.data()), sizeof one.face)) {
                break;
            }
            for (size_t c = 0; c < 256; c++) {
                one.own[c] |= 0xFF000000u;
                one.grey[c] = InGrey(one.own[c]);
            }
            for (size_t c = 0; c < one.face.size(); c++) {
                one.greyFace[c] = one.face[c] >> 24 ? InGrey(one.face[c]) : 0;
            }
            out.push_back(std::move(one));
        }
        return out;
    }();
    for (const Portrayed &one : all) {
        if (one.key == (key == "shin" ? "gouki" : key)) {
            return &one;
        }
    }
    return nullptr;
}
void Portrait(const Paper &p, const std::string &key, int x, bool own, bool turned = false) { // (from the picture's top: they end there in the game's own art, so that nothing looks cut off; their flat foot is behind the black bar. turned: looking left, its other side there)
    if (const Portrayed *f = PortraitOf(key)) {
        const auto &colours = own ? f->own : f->grey;
        for (int v = 0; v < f->h; v++) {
            for (int u = 0; u < f->w; u++) {
                if (const uint8_t d = f->dots[static_cast<size_t>(v) * f->w + u]) {
                    p.Dot(x + (turned ? f->w - 1 - u : u), v, colours[d]);
                }
            }
        }
    }
}
void Arc(const Paper &p, double cx, double cy, double rx, double ry, double from, double to, Rgb c, int width = 1) { // (degrees, clockwise from the right)
    for (double a = std::max(from, to - 360); a <= to; a += 40 / rx) {
        const double q = a * kPi / 180;
        const int x = Round(cx + rx * std::cos(q)), y = Round(cy + ry * std::sin(q));
        p.Box(x, y, x + width - 1, y + width - 1, c);
    }
}
void Oval(const Paper &p, double cx, double cy, double rx, double ry, Rgb c, int ring = 0) {
    p.Round(Round(cx - rx), Round(cy - ry), Round(cx + rx), Round(cy + ry), c, ring);
}
// The original's ring round the one chosen, blue for the first player and green for the second (the user, 2026-12-30: "the same rings and colors as stock"). Measured on its own
// select screen: 41 by 27 dots, 2 thick, three lights running round it to the left over the top, each 8 shades of 15 degrees, a shade further every 2 frames
constexpr std::array<std::array<Rgb, 8>, 2> kLights{{{{{192, 248, 248}, {112, 224, 248}, {0, 152, 232}, {0, 112, 192}, {0, 80, 168}, {0, 56, 144}, {0, 32, 112}, {0, 8, 80}}},
                                                    {{{248, 248, 0}, {168, 248, 48}, {112, 208, 0}, {64, 160, 0}, {40, 128, 0}, {24, 104, 0}, {8, 80, 0}, {0, 56, 0}}}}};
constexpr std::array<Rgb, 2> kWhose{{{0, 112, 192}, {40, 128, 0}}}; // (what else is in the ring's colour: one shade of it)
void Lights(const Paper &p, int cx, int cy, int rx, int ry, int width, int whose, int frame) {
    const double w = rx + .5, h = ry + .5;
    for (int y = -ry; y <= ry; y++) {
        for (int x = -rx; x <= rx; x++) {
            const double out = x * x / (w * w) + y * y / (h * h), in = x * x / ((w - width) * (w - width)) + y * y / ((h - width) * (h - width));
            if (out <= 1 && in > 1) {
                const double at = std::atan2(-y / h, x / w) * 180 / kPi, behind = std::fmod(20 + frame / 2 % 8 * 15 - at + 720, 120);
                p.Dot(cx + x, cy + y, Pack(kLights[static_cast<size_t>(whose)][static_cast<size_t>(std::clamp(static_cast<int>(behind / 15), 0, 7))]));
            }
        }
    }
}
void Leaning(const Paper &p, double x0, double y0, double y1, Rgb c) { // (a band to the right edge, its left end slanted)
    p.Fill({{x0 + (y1 - y0) * kLean, y0}, {kWide + 40.0, y0}, {kWide + 40.0, y1}, {x0, y1}}, c);
}
// The banner's two strips have one slanted end between them, and both words stand in the middle of it (the user, 2026-12-30: "not symmetrical", "not flush")
constexpr int kStrip = 182, kStripTo = 196, kPanel = 197; // (rows: the orange one, a row of paper, the black one to the page's foot)
int StripAt(double w) { // (the orange one's lower left corner, the black one's, w wide, going on)
    return ui::Round(kWide - w + (kHigh - kStripTo) * kLean);
}
int Middle(double w, const Sprite &s) { // (where a word begins, in the middle of a black strip w wide)
    return ui::Round(kWide - w / 2 + (kHigh - kPanel) * kLean / 4 - s.w / 2.0);
}
void Banner(const Paper &p, const char *small, const char *big, double t, double out = 0) { // (two of them, from the right: what is to be chosen)
    const Sprite &s = *Find(kBig, small), &b = *Find(kBig, big);
    const double w = b.w + 44, stay = 1 - Ease(out), k = Quick(t / 16) * stay, k2 = Quick((t - 5) / 16) * stay;
    if (k > 0) {
        const int off = Round((1 - k) * w);
        Leaning(p, StripAt(w) + off, kStrip, kStripTo, kHot);
        p.Put(s, Middle(w, s) + off, 185, kInk);
    }
    if (k2 > 0) {
        const int off = Round((1 - k2) * w);
        Leaning(p, kWide - w + off, kPanel, kHigh, kInk);
        p.Put(b, Middle(w, b) + off, kPanel + (kHigh - kPanel - b.h) / 2, kPaper);
    }
}
// What is asked changes with the banner there: it stays, its end glides to the new word's width, and the words roll up, the old ones out and the new ones in
// (the user, 2026-12-30, of the banner going and coming again: "buggy looking"). k: how far, 0 to 1
struct Asking {
    const char *small, *big;
};
void Rolled(const Paper &p, const Asking &from, const Asking &to, double k) {
    const Sprite &b0 = *Find(kBig, from.big), &b1 = *Find(kBig, to.big), &s0 = *Find(kBig, from.small), &s1 = *Find(kBig, to.small);
    const double w = b0.w + (b1.w - b0.w) * k + 44;
    static std::vector<uint32_t> kept;
    const auto within = [&](int top, int bottom, const auto &draw) { // (nothing of the rolling words outside their own strip)
        kept.assign(p.px, p.px + static_cast<size_t>(kWide) * kHigh);
        draw();
        std::copy(kept.begin(), kept.begin() + static_cast<ptrdiff_t>(kWide) * top, p.px);
        std::copy(kept.begin() + static_cast<ptrdiff_t>(kWide) * bottom, kept.end(), p.px + static_cast<size_t>(kWide) * bottom);
    };
    const int up = Round(24 * k), little = Round(14 * k), row = kPanel + (kHigh - kPanel - b1.h) / 2;
    within(kPanel, kHigh, [&] {
        Leaning(p, kWide - w, kPanel, kHigh, kInk);
        p.Put(b0, Middle(w, b0), row - up, kPaper);
        p.Put(b1, Middle(w, b1), row + 24 - up, kPaper);
    });
    within(kStrip, kStripTo, [&] {
        Leaning(p, StripAt(w), kStrip, kStripTo, kHot);
        if (strcmp(from.small, to.small)) {
            p.Put(s0, Middle(w, s0), 185 - little, kInk);
            p.Put(s1, Middle(w, s1), 199 - little, kInk);
        } else {
            p.Put(s1, Middle(w, s1), 185, kInk);
        }
    });
}
void Plaque(const Paper &p, const std::string &name, double t) { // (their name on black, from the left edge, standing on the black bar at their foot: never over a face, the user, 2026-12-28)
    if (const Sprite *s = Find(kBig, name)) {
        const int off = Round((1 - Quick(t / 10)) * (s->w + 50)), y = kHigh - 27 - 25;
        p.Fill({{-40.0, double(y)}, {s->w + 24.0 - off + 26 * kLean, double(y)}, {s->w + 24.0 - off, y + 26.0}, {-40.0, y + 26.0}}, kInk);
        p.Put(*s, 14 - off, y + 4, kPaper);
    }
}
// Where a portrait stands: the face in the middle of its half of the page, clear of the bubbles. The art that the game cuts off at the picture's edge stays at the edge
bool CutOff(const Portrayed &f) {
    int cut = 0;
    for (int v = 0; v < f.h; v++) {
        cut += f.dots[static_cast<size_t>(v) * f.w] != 0;
    }
    return cut > 40;
}
int Stand(const Portrayed &f, int face) {
    if (kWide != kPageWide) { // (4:3: the face in the middle of what the bubbles leave; more of what is behind them is off the page)
        return std::min(CutOff(f) ? 0 : 60, 88 - (static_cast<int>(f.w) - face));
    }
    return CutOff(f) ? 0 : std::max(-8, std::min(150 - (static_cast<int>(f.w) - face), 330 - static_cast<int>(f.w)));
}
void Foot(const Paper &p, double k, double to) { // (the black bar a portrait stands behind; its right end leans as the banners' left ones, up to `to` at the bottom)
    if (k > 0) {
        const double y = kHigh - Round(27 * k);
        p.Fill({{0, y}, {to + 9 + 27 * kLean, y}, {to + 9, y + 27}, {0, y + 27}}, kPaper); // (nothing of them in the gap before the banner)
        p.Fill({{0, y}, {to + 27 * kLean, y}, {to, y + 27}, {0, y + 27}}, kInk);
    }
}
void Saying(const Paper &p, const std::string &text, double room) { // (two lines of small print in it; on a 4:3 page up to three, in the room the banner leaves)
    if (text.empty()) {
        return;
    }
    if (kWide != kPageWide) {
        const auto lines = Broken(text, static_cast<int>(room) - 14);
        const int step = lines.size() > 2 ? 8 : 10, top = kHigh - 27 + (lines.size() > 2 ? 2 : lines.size() > 1 ? 5 : 10);
        for (size_t i = 0; i < lines.size(); i++) {
            Tiny(p, 10, top + static_cast<int>(i) * step, lines[i], kPaper);
        }
        return;
    }
    const int y = kHigh - 27;
    size_t cut = text.size();
    if (TinyWidth(text) > 200) { // (broken where the first line is about full)
        while ((cut = text.rfind(' ', cut - 1)) != std::string::npos && TinyWidth(text.substr(0, cut)) > 236) {
        }
        for (size_t c = cut; (c = text.rfind(' ', c - 1)) != std::string::npos && c > 0;) { // (... the two of about a length)
            if (TinyWidth(text.substr(c + 1)) > 200 || TinyWidth(text.substr(0, c)) < 150) {
                break;
            }
            cut = c;
        }
    }
    Tiny(p, 12, y + 5, text.substr(0, cut), kPaper);
    if (cut < text.size()) {
        Tiny(p, 12, y + 15, text.substr(cut + 1), kPaper);
    }
}
std::string BigName(const std::string &key) {
    return key == "gouki" ? "AKUMA" : key == "chunli" ? "CHUN-LI" : key == "shin" ? "SHIN AKUMA" : key.empty() ? "RANDOM" : [&] {
        std::string out = key;
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
        return out;
    }();
}
const Sprite *Named(const std::string &key) {
    return Find(kBig, BigName(key));
}
template <typename T, size_t N> const T *ByKey(const T (&all)[N], const std::string &key) {
    for (const T &one : all) {
        if (one.key == (key == "shin" ? "gouki" : key)) {
            return &one;
        }
    }
    return nullptr;
}
// Every fighter as they stand, in each of their colours, from the player's own game (solo_parts.cpp, solo_colors.bin)
struct Standing {
    struct Cell {
        int frames = 1;
        std::vector<uint8_t> dots;
    };
    int w = 0, h = 0, turn = 0, head = 0, crown = 0; // (turn: the frames of all the cells; where their head is: its middle, and its top)
    std::vector<std::vector<uint32_t>> sets;
    std::vector<Cell> cells;
};
constexpr const char *kKeys[] = {"gill", "alex", "ryu", "yun", "dudley", "necro", "hugo", "ibuki", "elena", "oro", "yang", "ken", "sean", "urien", "gouki", "shin", "chunli", "makoto", "q", "twelve", "remy"}; // (the game's numbers)
const Standing *StandingOf(const std::string &key) {
    static const std::map<std::string, Standing> all = [] {
        std::map<std::string, Standing> out;
        std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())).parent_path() / "solo_colors.bin", std::ios::binary);
        const auto read = [&](void *to, size_t size) { return static_cast<bool>(in.read(static_cast<char *>(to), static_cast<std::streamsize>(size))); };
        char mark[8] = {};
        uint16_t head[6];
        if (!read(mark, 8) || memcmp(mark, "SOLOCOL1", 8)) {
            return out;
        }
        while (read(head, sizeof head) && head[0] < std::size(kKeys) && head[1] <= 512 && head[2] <= 288 && head[3] <= 1200 && head[4] < 256 && head[5] >= 1 && head[5] <= 7) {
            Standing one;
            one.w = head[1], one.h = head[2];
            one.sets.assign(head[5], std::vector<uint32_t>(256, 0));
            bool whole = head[3] > 0;
            for (auto &set : one.sets) {
                whole = whole && read(set.data() + 1, head[4] * size_t{4});
            }
            for (int i = 0; whole && i < head[3]; i++) {
                uint16_t frames = 0;
                Standing::Cell cell;
                cell.dots.resize(static_cast<size_t>(one.w) * one.h);
                whole = read(&frames, 2) && read(cell.dots.data(), cell.dots.size());
                cell.frames = std::max<int>(frames, 1), one.turn += cell.frames;
                one.cells.push_back(std::move(cell));
            }
            if (!whole) {
                break;
            }
            one.crown = one.h; // (the head: the middle of the highest 16 rows of the first picture)
            const auto &first = one.cells[0].dots;
            int sum = 0, dots = 0;
            for (int v = 0; v < one.h; v++) {
                for (int u = 0; u < one.w; u++) {
                    if (first[static_cast<size_t>(v) * one.w + u]) {
                        one.crown = std::min(one.crown, v);
                        if (v < one.crown + 16) {
                            sum += u, dots++;
                        }
                    }
                }
            }
            one.head = head[0] == 0 ? 108 : dots ? sum / dots : one.w / 2; // (Gill: his hair is the highest, and far behind him; his face read off his picture)
            out[kKeys[head[0]]] = std::move(one);
        }
        return out;
    }();
    const auto it = all.find(key);
    return it == all.end() ? nullptr : &it->second;
}
// The bubble of the fighter taken, open: they stand in it, head and shoulders, and each step left or right rolls the next colour in. `open`: how far, 0 to 1
// World Tour's cities (solo_parts.cpp, solo_city.bin): the stages, 512 x 224, and what some fighters do while they wait
struct Cities {
    struct Waiting {
        Standing how;
        int left = 0, lift = 0; // (from their middle; over the floor)
    };
    std::vector<uint8_t> all;
    std::map<uint32_t, const uint8_t *> stages;
    std::map<std::string, Waiting> people;
    Cities() {
        std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t *>(cps3recomp::g_solo.portraits.c_str())).parent_path() / "solo_city.bin", std::ios::binary);
        all.assign(std::istreambuf_iterator<char>(in), {});
        if (all.size() < 8 || memcmp(all.data(), "SOLOCIT1", 8)) {
            all.clear();
        }
        for (size_t at = 8; at + 12 <= all.size();) {
            uint32_t head[3];
            memcpy(head, &all[at], sizeof head), at += sizeof head;
            if (head[2] > all.size() - at) {
                break;
            }
            if (head[0] == 1 && head[2] == 512 * 224 * 3) {
                stages[head[1]] = &all[at];
            } else if (head[0] == 2 && head[1] < std::size(kKeys)) {
                Take(&all[at], head[2], people[kKeys[head[1]]]);
            }
            at += head[2];
        }
    }
    static void Take(const uint8_t *from, size_t size, Waiting &to) {
        size_t at = 0;
        const auto read = [&](void *into, size_t n) {
            const bool there = n <= size - at;
            if (there) {
                memcpy(into, from + at, n), at += n;
            }
            return there;
        };
        int16_t where[2];
        uint16_t head[6];
        if (!read(where, sizeof where) || !read(head, sizeof head) || !head[1] || !head[2] || head[1] > 512 || head[2] > 288 || head[4] > 255) {
            return;
        }
        Standing one;
        one.w = head[1], one.h = head[2], one.sets.assign(1, std::vector<uint32_t>(256, 0));
        bool whole = read(one.sets[0].data() + 1, head[4] * size_t{4});
        for (int i = 0; whole && i < head[3]; i++) {
            uint16_t frames = 0;
            Standing::Cell cell;
            cell.dots.resize(static_cast<size_t>(one.w) * one.h);
            whole = read(&frames, 2) && read(cell.dots.data(), cell.dots.size());
            cell.frames = std::max<int>(frames, 1), one.turn += cell.frames;
            one.cells.push_back(std::move(cell));
        }
        if (whole && !one.cells.empty()) {
            to.left = where[0], to.lift = where[1], to.how = std::move(one);
        }
    }
};
// One place with everybody who is fought there (was: whose version of it was shown before, k: how far this one has come)
void DrawPlace(const Paper &p, int fight, int was, double k, int across, uint64_t now, Rgb line) {
    static const Cities cities;
    constexpr int kFloor = 181, kUp = 23; // (the floor's line; the picture so much higher than in the fight, over the strip at the foot: 204 there, measured)
    const auto stage = [&](int one) -> const uint8_t * {
        const uint32_t s = static_cast<uint32_t>(cps3recomp::kTour[one].stage);
        for (const uint32_t n : {Views::kRemadeFrom + s, s}) {
            if (const auto it = cities.stages.find(n - 1); it != cities.stages.end()) {
                return it->second;
            }
        }
        return nullptr;
    };
    const uint8_t *to = stage(fight), *from = stage(was);
    const int part = Round(k * 256), aside = (512 - kWide) / 2;
    for (int y = 0; y < kHigh; y++) {
        for (int x = std::max(0, across); x < std::min(kWide, kWide + across); x++) {
            const size_t at = (static_cast<size_t>(std::min(y + kUp, kHigh - 1)) * 512 + static_cast<size_t>(x - across + aside)) * 3;
            uint32_t c = to ? Pack({to[at], to[at + 1], to[at + 2]}) : Pack(kSoft);
            if (to && from && from != to && part < 256) {
                const auto one = [&](size_t n) { return (from[at + n] * (256 - part) + to[at + n] * part) >> 8; };
                c = Pack({one(0), one(1), one(2)});
            }
            p.Dot(x, y, c);
        }
    }
    std::vector<int> here;
    for (int i = 0; i < cps3recomp::kTourFights; i++) {
        if (Together(i, fight)) {
            here.push_back(i);
        }
    }
    const auto draw = [&](size_t n, bool chosen) {
        const char *key = cps3recomp::kTour[here[n]].key;
        const auto it = cities.people.find(key);
        const bool waits = it != cities.people.end() && !it->second.how.cells.empty();
        const Standing *s = waits ? &it->second.how : StandingOf(key);
        if (!s || s->cells.empty()) {
            return;
        }
        const bool turned = here.size() > 1 && n == here.size() - 1; // (the last of them looks back at the others)
        const int middle = across + Round(kWide * (here.size() == 1 ? .5 : n == 0 ? .29 : .71));
        int t = static_cast<int>(now % static_cast<uint64_t>(s->turn));
        size_t cell = 0;
        while (t >= s->cells[cell].frames) {
            t -= s->cells[cell++].frames;
        }
        const uint8_t *dots = s->cells[cell].dots.data();
        const uint32_t *ink = s->sets[0].data();
        // (their middle, their head: in the first picture, so that nothing trembles. The head begins at the first row with 12 dots: hair and arms may be over it)
        const uint8_t *first = s->cells[0].dots.data();
        int crown = -1, sum = 0, count = 0, x0 = s->w, x1 = 0;
        for (int v = 0; v < s->h; v++) {
            const int filled = static_cast<int>(std::count_if(first + v * s->w, first + (v + 1) * s->w, [](uint8_t d) { return d != 0; }));
            crown = crown < 0 && filled >= 12 ? v : crown;
            for (int u = 0; u < s->w; u++) {
                if (first[v * s->w + u]) {
                    x0 = std::min(x0, u), x1 = std::max(x1, u);
                    if (crown >= 0 && v < crown + 16) {
                        sum += u, count++;
                    }
                }
            }
        }
        const int centre = waits ? -it->second.left : (x0 + x1) / 2, top = kFloor - (waits ? it->second.lift : 0) - s->h + 1;
        const auto column = [&](int u) { return middle + (turned ? centre - u : u - centre); };
        for (int y = kFloor - 5; y <= kFloor + 5; y++) { // (the shadow under them)
            for (int x = middle - 32; x <= middle + 32; x++) {
                if (x >= 0 && x < kWide && (x - middle) * (x - middle) / 1024.0 + (y - kFloor) * (y - kFloor) / 30.0 < 1) {
                    const uint32_t c = p.px[static_cast<size_t>(y) * kWide + x];
                    p.Dot(x, y, 0xFF000000u | (c >> 1 & 0x7F7F7F));
                }
            }
        }
        for (const bool under : {true, false}) {
            for (int v = 0; v < s->h; v++) {
                for (int u = 0; u < s->w && (chosen || !under); u++) {
                    if (const uint8_t d = dots[v * s->w + u]) {
                        const int x = column(u), y = top + v;
                        if (under) {
                            for (const auto &[i, j] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                                p.Dot(x + i, y + j, Pack(line));
                            }
                        } else {
                            p.Dot(x, y, ink[d]);
                        }
                    }
                }
            }
        }
        if (const int best = cps3recomp::g_solo.tourBest ? cps3recomp::g_solo.tourBest(here[n]) : 0; best && count) { // (how far one has come with them)
            const std::string text = std::to_string(best) + "/3";
            const bool tall = top + crown < 56; // (no room over them: beside their head, behind them)
            const int w = TinyWidth(text) + 7, x = column(sum / count) - w / 2 + (!tall ? 0 : turned ? 30 : -30), y = tall ? 44 : top + crown - 16;
            p.Box(x, y, x + w - 1, y + 12, kInk);
            Tiny(p, x + 4, y + 3, text, best == 3 ? kHot : kPaper);
        }
    };
    for (const bool chosen : {false, true}) { // (the chosen one over the others)
        for (size_t n = 0; n < here.size(); n++) {
            if ((here[n] == fight) == chosen) {
                draw(n, chosen);
            }
        }
    }
}
void Opened(const Paper &p, const cps3recomp::SoloSelect::Side &side, double x, double y, double open, int frame, bool blink, double beat, int whose) {
    const Standing *s = StandingOf(side.key);
    const int rx = Round(22 + 12 * open), ry = Round(15 + 10 * open), cx = Round(std::min(x, kWide - 12.0 - rx)), cy = Round(std::clamp(y, 3.0 + ry, 178.0 - ry)); // (whole on the page, clear of the banner)
    Oval(p, cx, cy, rx + 2, ry + 2, kPaper);
    Oval(p, cx, cy, rx, ry, blink ? kWhose[static_cast<size_t>(whose)] : kSoft);
    Lights(p, cx, cy, rx, ry, 3, whose, frame); // (only the ring round them, nothing black: the user, 2026-12-30)
    if (!s) {
        return;
    }
    int at = frame % s->turn;
    const Standing::Cell *cell = s->cells.data();
    while (at >= cell->frames) {
        at -= cell->frames, cell++;
    }
    const int wide = 2 * rx + 6, by = Round((1 - Quick(side.colourSince / 8.0)) * wide) * side.colourWay, head = s->head;
    for (int v = 0; v < s->h; v++) {
        for (int u = 0; u < s->w; u++) {
            const uint8_t d = cell->dots[static_cast<size_t>(v) * s->w + u];
            for (const int old : {0, 1}) {
                const int px = u - head + by - (old ? wide * side.colourWay : 0), py = v - s->crown + 5 - ry;
                const double ex = px / (rx - 2.6), ey = py / (ry - 2.6);
                if (d && ex * ex + ey * ey < 1 && (!old || by)) {
                    const auto &set = s->sets[static_cast<size_t>(std::clamp(old ? side.colourWas : side.colour, 0, static_cast<int>(s->sets.size()) - 1))];
                    p.Dot(cx + px, cy + py, set[d]);
                }
            }
        }
    }
    if (open > .9 && !blink && beat >= 0) {
        const int pulse = std::fmod(beat, kBeat) < 10 ? 1 : 0;
        for (int h = 0; h < 6; h++) {
            p.Box(cx - rx - 8 + h - pulse, cy - h, cx - rx - 8 + h - pulse, cy + h, kWhose[static_cast<size_t>(whose)]);
            p.Box(cx + rx + 8 - h + pulse, cy - h, cx + rx + 8 - h + pulse, cy + h, kWhose[static_cast<size_t>(whose)]);
        }
    }
}
void SuperArt(const Paper &p, const std::string &key, int art, double t, double since, double done, double beat) { // (three discs lying on each other, the one chosen on top)
    const double cx = On(396, 280), cy = 104;
    if (t < 20) {
        Arc(p, cx, cy, 98, 27, 0, t * 26, kHot);
        Arc(p, cx, cy, 98, 27, std::max(0.0, t * 26 - 50), t * 26, kInk, 2);
        return;
    }
    const double k = Quick((t - 20) / 10);
    for (const int j : {2, 1}) {
        Oval(p, cx + j * 5 * k, cy + j * 13 * k, 98 - j * 5, 27 - j, kInk);
        Oval(p, cx + j * 5 * k, cy + j * 13 * k, 97 - j * 5, 26 - j, j == 1 ? kPale : Rgb{228, 224, 213});
    }
    const bool blink = done >= 0 && done < 24 && static_cast<int>(done) / 4 % 2 == 0;
    const int y = Round(cy + (1 - Quick(since / 8)) * 14);
    Oval(p, cx, y, 98, 27, kInk);
    if (blink) {
        Oval(p, cx, y, 97, 26, kHot);
    }
    const Rgb word = blink ? kInk : kPaper, mark = blink ? kInk : kHot;
    const SoloCharacter *who = ByKey(kSoloCharacters, key);
    const SoloHelp *help = ByKey(kSoloHelp, key);
    std::string name = who && who->supers[art].name ? who->supers[art].name : "";
    const std::string number(static_cast<size_t>(art) + 1, 'I');
    if (WordsWidth(name, 172) <= 172) {
        Words(p, Round(cx) - WordsWidth(name, 172) / 2, y - 3, name, word, 172);
        Words(p, Round(cx) - WordsWidth(number) / 2, y - 19, number, mark);
    } else { // (a long one on two lines, its number before it)
        const size_t cut = name.rfind(' ', name.size() / 2 + 2);
        const std::string first = name.substr(0, cut), second = name.substr(cut + 1);
        const int wide = WordsWidth(number) + 8 + WordsWidth(first), x = Round(cx) - wide / 2;
        Words(p, x, y - 18, number, mark);
        Words(p, x + wide - WordsWidth(first), y - 18, first, word);
        Words(p, Round(cx) - WordsWidth(second) / 2, y - 3, second, word);
    }
    if (help && help->advised[art] == 2) {
        const std::string tag = "GOOD TO START WITH";
        const int w = TinyWidth(tag) / 2;
        p.Box(cx - w - 5, y + 12, cx + w + 4, y + 21, kHot);
        Tiny(p, Round(cx) - w, y + 13, tag, kInk);
    }
    if (done < 0) {
        const int pulse = std::fmod(beat, kBeat) < 10 ? 1 : 0;
        for (int h = 0; h < 6; h++) {
            p.Box(cx - h, cy - 47 + h - pulse, cx + h, cy - 47 + h - pulse, kHot);
            p.Box(cx - h, cy + 69 - h + pulse, cx + h, cy + 69 - h + pulse, kHot);
        }
    }
}
// Where each face is in its portrait, turned to the left: its middle, and its chin (read off a sheet of all of them, 2026-12-28), so that nothing lies over a face
struct FaceAt {
    const char *key;
    int x, chin;
};
constexpr FaceAt kFaceAt[] = {{"alex", 165, 88}, {"chunli", 200, 98}, {"dudley", 170, 85}, {"elena", 165, 92}, {"gill", 90, 104}, {"gouki", 85, 100}, {"hugo", 155, 82}, {"ibuki", 120, 97}, {"ken", 140, 100}, {"makoto", 140, 102}, {"necro", 52, 108},
                              {"oro", 115, 100}, {"q", 130, 98}, {"remy", 130, 95}, {"ryu", 200, 95}, {"sean", 78, 105}, {"twelve", 125, 125}, {"urien", 85, 92}, {"yang", 150, 95}, {"yun", 235, 90}};
FaceAt FaceOf(const std::string &key) {
    for (const FaceAt &one : kFaceAt) {
        if (one.key == (key == "shin" ? "gouki" : key)) {
            return one;
        }
    }
    return {"", 140, 95};
}
// (the checks, SOLO_FACES=1: every fighter in turn on the versus screen and the next opponent's, two at a time, 8 frames each)
const char *Checked(int frame, int which) {
    static const bool on = getenv("SOLO_FACES") != nullptr;
    return on && frame >= 0 ? kFaceAt[static_cast<size_t>(frame / 8 * 2 + which) % std::size(kFaceAt)].key : nullptr;
}
// From one of these pages to the next: the one before goes off to the left as one sheet, pushed by an orange edge that leans as everything here does, the
// new one coming together behind it (the user: "could be better transition and animated", 2026-12-28)
struct Sheet {
    std::vector<uint32_t> last, from;
    int kind = -1, frame = -1000, at = -1000, way = 1;
    static constexpr int kTakes = 24;
    void Come(int now, int page) { // (page: which kind it is)
        if (frame - now > 60 || now - frame > 90 || last.size() != static_cast<size_t>(kWide) * kHigh) { // (from nowhere: another run, or a fight between)
            last.clear(), from.clear();
        }
        if (page != kind || last.empty()) {
            from = last, at = now, way = page < kind ? -1 : 1;
            kind = page;
        }
        frame = now;
    }
    bool Going() const {
        return !from.empty() && frame - at < kTakes;
    }
    void Under(uint32_t *px) const { // (the page before, as it was, to draw over)
        if (Going()) {
            std::copy(from.begin(), from.end(), px);
        }
    }
    void Over(uint32_t *px, bool sweeps) {
        if (sweeps && Going()) {
            const int far = ui::Round((kWide + kHigh * kLean + 30) * Ease((frame - at + 1.0) / kTakes)); // (how far the edge has come)
            const Paper p{px};
            for (int y = 0; y < kHigh; y++) {
                const int lean = ui::Round((kHigh - y) * kLean), edge = way > 0 ? kWide + lean - far : lean - ui::Round(kHigh * kLean) - 30 + far;
                for (int x = 0; x < kWide; x++) {
                    const int past = way > 0 ? edge - x : x - edge; // (over 0: still the page before)
                    if (past > 0) {
                        const int f = x + way * far;
                        px[static_cast<size_t>(y) * kWide + x] = f >= 0 && f < kWide ? from[static_cast<size_t>(y) * kWide + f] : Pack(kPaper);
                    } else if (past > -26) {
                        p.Dot(x, y, Pack(past > -3 || past < -23 ? kInk : kHot));
                    }
                }
            }
        }
        last.assign(px, px + static_cast<size_t>(kWide) * kHigh);
    }
} g_sheet;
// Somebody large in a leaning panel to the right edge, their name at its foot
void Aside(const Paper &p, const std::string &key, double x0, double y0, double y1, double in, Rgb back, double named) {
    const double k = (y1 - y0) * kLean, left0 = x0 + (1 - in) * 330;
    if (in <= 0) {
        return;
    }
    p.Fill({{left0 + k, y0}, {kWide + 40.0, y0}, {kWide + 40.0, y1 - 1}, {left0, y1 - 1}}, back);
    if (const Portrayed *f = PortraitOf(key)) {
        const FaceAt face = FaceOf(key); // (the face in the middle between the slanted edge, at its own height, and the picture's; never the art's cut side: the user, 2026-12-28)
        const double edge = x0 + (y1 - (face.chin - 45)) * kLean;
        const int left = Round(std::max<double>(kWide - f->w, (edge + kWide) / 2 - face.x) + (1 - in) * 330);
        for (int v = 0; v < f->h && y0 + v < y1; v++) {
            const double edge = left0 + k * (1 - v / (y1 - y0));
            for (int c = 0; c < f->w; c++) {
                if (const uint8_t d = f->dots[static_cast<size_t>(v) * f->w + f->w - 1 - c]; d && left + c > edge - 1.5) { // (up to under the line)
                    p.Dot(left + c, static_cast<int>(y0) + v, f->own[d]);
                }
            }
        }
    }
    p.Line({left0 + k, y0}, {left0, y1 - 1}, kInk, 2);
    if (const Sprite *s = Find(kBig, BigName(key)); s && named > 0) {
        const int x = Round(kWide - (s->w + 40) * Quick(named / 12));
        Leaning(p, x, y1 - 26, y1 - 1, kInk);
        p.Put(*s, x + 24, static_cast<int>(y1) - 23, kPaper);
    }
}
// The bubbles at select, each on a spring: the neighbours of the one come to make room, and all swing back as one goes on (the user: "can we animate the bubbles?", 2026-12-28)
using cps3recomp::kSoloColumns, cps3recomp::kSoloRows;
struct Bubbles {
    struct One {
        double x = 0, y = 0, vx = 0, vy = 0;
    };
    std::array<One, kSoloRows * kSoloColumns> all{};
    int frame = 0;
    static double X(int i) { return On(328, 208) + i % kSoloColumns * On(42, 40) + i / kSoloColumns * On(11, 6); }
    static double Y(int i) { return 164 - i / kSoloColumns * 28; }
    void Step(int now, int at, bool still, bool open) { // (open: the one it is at is open, twice as large: the others step aside for it)
        const int steps = std::clamp(now - frame, 0, 4);
        frame = now;
        if (still) {
            all = {};
        }
        for (int s = 0; s < steps && !still; s++) {
            for (int i = 0; i < static_cast<int>(all.size()); i++) {
                One &b = all[static_cast<size_t>(i)];
                double tx = 0, ty = 0;
                if (at >= 0 && i != at) {
                    const double dx = X(i) - X(at), dy = (Y(i) - Y(at)) * 1.5, far = std::sqrt(dx * dx + dy * dy), push = 1.5 * Clamp(1 - (far - 40) / 120);
                    tx = dx / far * push, ty = dy / far * push;
                    if (open) {
                        const double ox = std::min(X(at), kWide - 46.0), oy = std::clamp(Y(at), 28.0, 153.0), ex = X(i) - ox, ey = Y(i) - oy, r = std::sqrt(ex * ex / 4096 + ey * ey / 1521), out = std::sqrt(r * r + .5) / r;
                        tx = ex * out + ox - X(i), ty = ey * out + oy - Y(i);
                    }
                }
                const auto pull = [](double &v, double &speed, double to) { speed = (speed + (to - v) * .16) * .6, v += speed; };
                pull(b.x, b.vx, tx), pull(b.y, b.vy, ty);
            }
        }
    }
} g_bubbles;
bool SelectScreen(const cps3recomp::SoloSelect &given, uint32_t *pixels, int width, int height) {
    TakeShape();
    cps3recomp::SoloSelect view = given;
    for (int i = 0; i < 2 && view.versus; i++) {
        if (const char *key = Checked(view.side[i].since - 40, i)) {
            view.side[i].key = key;
        }
    }
    using namespace cps3recomp;
    static std::vector<uint32_t> px;
    px.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    const Paper p{px.data()};
    const double age = view.age, t = view.page;
    g_sheet.Come(view.frame, view.versus ? 3 : view.turn);
    if (view.versus) { // (its two halves close over the page before)
        g_sheet.Under(px.data());
    }
    if (view.versus) { // (each comes from their own side, the other's on orange as on the page before; they meet on a slanted line, and the VS is struck there)
        const double v = view.side[0].since, meet = Quick(v / 14), hit = v - 12;
        const auto edge = [](double y) { return On(313, 249) - y * kLean; };
        for (int i = 0; i < 2; i++) {
            const auto &side = view.side[i];
            const int off = Round((1 - meet) * 330) * (i ? 1 : -1);
            if (i) {
                p.Fill({{edge(0) + off, 0}, {kWide + 40.0 + off, 0}, {kWide + 40.0 + off, kHigh - 1.0}, {edge(kHigh - 1) + off, kHigh - 1.0}}, kHot);
            } else {
                p.Fill({{-1.0, 0}, {std::max(-1.0, edge(0) + off), 0}, {std::max(-1.0, edge(kHigh - 1) + off), kHigh - 1.0}, {-1.0, kHigh - 1.0}}, kSoft);
            }
            if (const Portrayed *f = PortraitOf(side.key)) {
                const int side0 = std::min(-2, On(118, 78) - (f->w - FaceOf(side.key).x)), x = (i ? kWide - f->w - side0 : side0) + off; // (their face clear of the VS, their cut side out of the picture)
                for (int y = 0; y < std::min<int>(f->h, kHigh); y++) {
                    for (int u = 0; u < f->w; u++) {
                        const int at = x + (i ? f->w - 1 - u : u);
                        if (const uint8_t d = f->dots[static_cast<size_t>(y) * f->w + u]; d && (at > edge(y) + off) == (i == 1)) {
                            p.Dot(at, y, f->own[d]);
                        }
                    }
                }
            }
            p.Line({edge(0) + off, 0}, {edge(kHigh - 1) + off, kHigh - 1.0}, kInk, 3);
        }
        const double up = kHigh - 27 * Quick((v - 2) / 10); // (the portraits' flat foot is behind black)
        p.Box(0, up, kWide, kHigh, kInk);
        for (int i = 0; i < 2; i++) { // (their names, and over them the super art they brought)
            const auto &side = view.side[i];
            const Sprite *s = Find(kBig, BigName(side.key));
            const double k = Quick((v - 14) / 12);
            if (!s || k <= 0) {
                continue;
            }
            const SoloCharacter *who = ByKey(kSoloCharacters, side.key);
            const std::string art = who && who->supers[side.art].name ? std::string(static_cast<size_t>(side.art) + 1, 'I') + "  " + who->supers[side.art].name : "";
            const int w = s->w + 24, tag = TinyWidth(art) + 14, far = Round((1 - k) * (std::max(w, tag) + 30));
            if (i) {
                p.Put(*s, kWide - w + 12 + far, kHigh - 24, kPaper);
                p.Box(kWide - tag + far, kHigh - 38, kWide, kHigh - 28, kPaper);
                Tiny(p, kWide - tag + 7 + far, kHigh - 37, art, kInk);
            } else {
                p.Put(*s, 14 - far, kHigh - 24, kPaper);
                p.Box(0, kHigh - 38, tag - far, kHigh - 28, kHot);
                Tiny(p, 7 - far, kHigh - 37, art, kInk);
            }
        }
        if (const Sprite *s = Find(kBig, "VS"); s && hit >= 0) {
            const double grow = 5 * (1 - Quick(hit / 8)), y0 = 78 - grow, y1 = 144 + grow, half = s->w / 2.0 + 16 + grow, lean = (y1 - y0) * kLean / 2, cx = edge(111);
            p.Fill({{cx - half + lean, y0}, {cx + half + lean, y0}, {cx + half - lean, y1}, {cx - half - lean, y1}}, hit < 4 ? kPaper : kInk);
            p.Put(*s, Round(cx) - s->w / 2, 111 - s->h / 2, hit < 4 ? kInk : kPaper);
        }
    } else {
        const auto &side = view.side[view.turn];
        const std::string key = side.random ? "" : side.key;
        const double picked = view.picked, art = picked - 30, since = side.since;
        const bool first = since + 8 > t, here = side.state >= 2, sparring = g_solo.sparringOn && g_solo.sparringOn(); // (first: the one it begins on)
        const double beat = g_solo.beat >= 0 ? g_solo.beat * kBeat : age; // (the music's)
        Halo(p, On(150, 98), 116, 70, beat, Clamp(view.turn || g_ringed ? 1 : t / 40), kUnderLine);
        std::string words;
        double foot = 0;
        if (here && t > 8) {
            const double k = picked >= 0 ? 1 : first ? Quick((t - 8) / 14) : Quick(since / 8);
            const Portrayed *f = PortraitOf(key);
            Portrait(p, key, Round(-(1 - k) * (first ? 330 : 60)) + (f ? Stand(*f, FaceOf(key).x) : 0), !(picked >= 0 && picked < 14 && static_cast<int>(picked) / 3 % 2)); // (in their own colours; grey only as they blink, chosen)
            Plaque(p, BigName(key), picked >= 0 ? 99 : first ? t - 20 : since + 4);
            const SoloHelp *help = side.random ? nullptr : ByKey(kSoloHelp, key);
            const SoloCharacter *who = side.random ? nullptr : ByKey(kSoloCharacters, key);
            if (view.took >= 0) {
                words = "Left and right pick the color. Then press again.";
            } else if (picked < 0) {
                words = side.random ? "The game picks someone for you." : key == "shin" ? "A stronger Akuma, hidden in the game." : key == "gill" ? "The last boss, hidden in the game. Not meant to be fair." : help ? help->line : who ? who->style : "";
            } else if (art > 24) {
                words = help && key != "shin" ? help->supers[side.art] : who && who->supers[side.art].note ? who->supers[side.art].note : "";
            }
            foot = first && picked < 0 ? Quick((t - 8) / 12) : 1;
        }
        // the places: each ring draws itself round as the page comes; the one chosen last, on top of its neighbours. Picked: off to the right
        const auto gone = [&](int column) { return picked >= 0 ? Ease((picked - 14 - (kSoloColumns - 1 - column) * 1.5) / 16) * 230 : (1 - Quick((view.back - column * 1.5) / 14)) * 230; }; // (one column after the other)
        const std::string on = !here ? "-" : key;
        const bool opens = view.took >= 0 || (picked >= 0 && picked < 40 && key != "shin" && StandingOf(key));
        g_bubbles.Step(view.frame, t >= 50 && (picked < 0 || opens) && here ? SoloPlace(on.c_str()) : -1, t < 50, opens && StandingOf(key));
        static double open = 0; // (the taken fighter's bubble)
        static int opened = 0;
        for (int i = std::clamp(view.frame - opened, 0, 30); i > 0; i--) {
            open += ((opens ? 1.0 : 0.0) - open) * .3;
        }
        opened = view.frame;
        for (int pass = 0; pass < 2 && t > 4 && (picked < 0 || picked < 36); pass++) {
            for (int i = 0; i < kSoloRows * kSoloColumns; i++) {
                const char *one = kSoloGrid[i / kSoloColumns][i % kSoloColumns];
                const int row = i / kSoloColumns, column = i % kSoloColumns;
                if (!one || (one == on) != (pass == 1)) {
                    continue;
                }
                const auto &b = g_bubbles.all[static_cast<size_t>(i)];
                const double bob = t < 50 ? 0 : .5 * Clamp((t - 50) / 40) * (1 + std::sin(2 * kPi * beat / kBeat - (column + row) * .7)); // (they float by one dot, a slow wave through all of them, one a bar: "more subtly", the user, 2026-12-30)
                const double x = Bubbles::X(i) + b.x + gone(column), y = Bubbles::Y(i) + b.y + bob, a = (t - 4) * 11 + (kSoloRows - 1 - row) * 27 + column * 9;
                if (t <= 44) {
                    Arc(p, x, y, 20, 13, std::max(0.0, a - (t - 4) * 10), a, kHot);
                    Arc(p, x, y, 20, 13, a - 40, a, kInk, 2);
                } else if (t < 50) {
                    Oval(p, x, y, 20, 13, kHot);
                } else {
                    if (!pass) { // (a pale gap to its neighbours: "clearer outlines separating each other", the user, 2026-12-28)
                        Oval(p, x, y, 21, 14, kPaper);
                    }
                    const bool blink = pass && picked >= 0 && picked < 14 && static_cast<int>(picked) / 3 % 2 == 0;
                    if (pass && open > .04 && StandingOf(key)) {
                        Opened(p, side, x, y, open, view.frame, blink, view.took >= 0 ? beat : -1, view.turn ? 1 : 0);
                        continue;
                    }
                    Oval(p, x, y, 20, 13, kInk);
                    if (blink) {
                        Oval(p, x, y, 19, 12, kPaper);
                    }
                    if (const Portrayed *f = *one ? PortraitOf(one) : nullptr) {
                        const auto &face = f->face;
                        for (int v = 0; v < 27; v++) {
                            for (int u = 0; u < 36; u++) {
                                if (const uint32_t c = face[static_cast<size_t>(v) * 36 + u]; c >> 24 && (u - 18) * (u - 18) / 380.0 + (v - 14) * (v - 14) / 156.0 < 1) { // (its black rim stays whole)
                                    p.Dot(Round(x) - 18 + u, Round(y) - 14 + v, c | 0xFF000000u);
                                }
                            }
                        }
                    } else {
                        Words(p, Round(x) - 4, Round(y) - 5, "?", kPaper);
                    }
                    if (pass) { // (on the face's own edge, as in the original: nothing black outside it)
                        Lights(p, Round(x), Round(y), 20, 13, 2, view.turn ? 1 : 0, view.frame);
                    }
                }
            }
        }
        const char *const asked = view.took >= 0 || (picked >= 0 && picked < 30 && key != "shin") ? "COLOR" : !view.turn ? "FIGHTER" : sparring ? "OPPONENT" : "PARTNER";
        const Asking ask{view.turn && !strcmp(asked, "COLOR") ? "SELECT THEIR" : "SELECT YOUR", asked};
        static Asking asks = ask, before = ask; // (what the banner says, what it said, and since when)
        static int changed = -1000, drawn = -1000;
        const double back = picked < 0 && view.back < 60 ? view.back - 4 : t - 30, leaves = Ease((picked - 14) / 12);
        if (strcmp(ask.big, asks.big)) {
            before = asks, asks = ask;
            changed = picked < 0 && back > 21 && view.frame - drawn < 3 ? view.frame : -1000; // (nothing to roll where no banner was)
        }
        drawn = picked < 30 && back > 21 ? view.frame : -1000;
        const double rolled = Ease((view.frame - changed) / 12.0);
        const double band = picked < 30 ? ((rolled < 1 ? Find(kBig, before.big)->w * (1 - rolled) + Find(kBig, asked)->w * rolled : Find(kBig, asked)->w) + 44) * Quick((back - 5) / 16) * (1 - leaves) : (Find(kBig, "SUPER ART")->w + 44) * Quick((art - 5) / 16);
        Foot(p, foot, std::min(!strcmp(asked, "COLOR") ? 330 + 70 * rolled : 400 - 70 * rolled, kWide - band - 8));
        if (foot >= 1 || t > 30) {
            Saying(p, words, kWide - Find(kBig, picked < 30 ? asked : "SUPER ART")->w - 44 - 8);
        }
        if (picked < 30) {
            if (rolled < 1 && picked < 0) {
                Rolled(p, before, asks, rolled);
            } else Banner(p, ask.small, asked, back, (picked - 14) / 12);
        } else {
            Banner(p, view.turn ? "SELECT THEIR" : "SELECT YOUR", "SUPER ART", art);
            SuperArt(p, key, side.art, art, art < 34 ? 99 : since, view.done, beat);
        }
    }
    g_sheet.Over(px.data(), !view.versus);
    Sized(px, pixels, width, height);
    return true;
}
int StageOf(const std::string &key) { // (whose place is where: GAME.md, "The stages' own names and times")
    static constexpr std::pair<const char *, int> kHomes[] = {{"alex", 2}, {"ken", 12}, {"ryu", 3}, {"yun", 4}, {"yang", 11}, {"dudley", 5}, {"necro", 6}, {"twelve", 20}, {"hugo", 7}, {"ibuki", 8}, {"elena", 9},
                                                              {"oro", 10}, {"sean", 13}, {"urien", 14}, {"gouki", 15}, {"shin", 16}, {"chunli", 17}, {"makoto", 18}, {"remy", 21}, {"gill", 1}, {"q", 5}};
    for (const auto &[one, stage] : kHomes) {
        if (key == one) {
            return stage;
        }
    }
    return 0;
}
// The next opponent: the two of them large, each in a leaning panel, their place at the left (the user's pick of the mockups, 2026-12-28)
bool RivalsScreen(const cps3recomp::SoloRivals &given, uint32_t *pixels, int width, int height) {
    TakeShape();
    cps3recomp::SoloRivals view = given;
    for (int i = 0; i < 2 && !view.one; i++) {
        if (const char *key = Checked(view.page - 64, i)) {
            view.key[i] = key;
        }
    }
    static std::vector<uint32_t> px;
    px.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    const Paper p{px.data()};
    const double t = view.page, since = view.since;
    const bool bonus = view.kind == 2, lit = t > 44 && !bonus;
    g_sheet.Come(view.frame, view.kind ? 5 : 2);
    const auto band = [&] {
        const double k = g_sheet.Going() ? 1 : Quick(t / 16); // (there already as the page before leaves)
        p.Box(0, 100, kWide * k, 123, kHot);
        if (const Sprite *s = Find(kBig, bonus ? "BONUS STAGE" : view.kind == 3 ? "FINAL STAGE" : view.kind ? "NEXT STAGE" : "FIRST STAGE"); s && k > .2) {
            p.Put(*s, Round(24 + (1 - Quick((t - 4) / 20)) * 380), 102, kInk);
        }
    };
    if (view.one) { // (one opponent: over the band, as tall as the picture)
        band();
    }
    for (int i = 0; i < (bonus ? 0 : view.one ? 1 : 2); i++) {
        const double u = Quick((t - 10 - i * 6) / 18), y0 = i ? 127 : 0, y1 = i || view.one ? 224 : 97, k = (y1 - y0) * kLean;
        if (u <= 0 || !*view.key[i]) {
            continue;
        }
        const bool on = view.at == i, blink = on && view.picked >= 0 && view.picked < 30 && view.picked / 4 % 2 == 0;
        const double go = Quick(std::min(since, t - 44) / 9), pull = (on ? go : since < 9 && since < t - 44 ? 1 - go : 0) * 26, x0 = (view.one ? On(200, 130) : On(262, 214)) - pull + (1 - u) * 300;
        const Rgb back = blink ? kPaper : on && lit ? kHot : kSoft;
        p.Fill({{x0 + k, y0}, {kWide + 40.0, y0}, {kWide + 40.0, y1 - 1}, {x0, y1 - 1}}, back);
        if (const Portrayed *f = PortraitOf(view.key[i])) {
            const auto &colours = blink ? f->grey : f->own;
            const FaceAt face = FaceOf(view.key[i]);
            const int left = Round((view.one ? kWide - f->w + 30 : On(416, 306) - face.x) - pull / 2 + (1 - u) * 300);
            const int down = view.one ? 0 : face.chin - 70; // (the chin just over the name: so much of the art's top is above the panel)
            for (int v = 0; v + down < f->h && y0 + v < y1; v++) {
                const double edge = x0 + k * (1 - v / (y1 - y0));
                for (int c = 0; c < f->w; c++) {
                    if (const uint8_t d = f->dots[static_cast<size_t>(v + down) * f->w + f->w - 1 - c]; d && left + c > edge - 1.5) {
                        p.Dot(left + c, static_cast<int>(y0) + v, colours[d]);
                    }
                }
            }
        }
        if (view.one) { // (the portrait's flat foot is behind black, as at character select)
            p.Fill({{x0 + 26 * kLean, y1 - 26}, {kWide + 40.0, y1 - 26}, {kWide + 40.0, y1 - 1}, {x0, y1 - 1}}, kInk);
        }
        p.Line({x0 + k, y0}, {x0, y1 - 1}, kInk, 2);
        if (const Sprite *s = Find(kBig, BigName(view.key[i])); s && t > 26 + i * 6) {
            const int x = Round(kWide - (s->w + 40) * Quick((t - 26 - i * 6) / 12));
            Leaning(p, x, y1 - 26, y1 - 1, kInk);
            p.Put(*s, x + 24, static_cast<int>(y1) - 23, on && lit ? kHot : kPaper);
        }
        const int dx = Round((1 - u) * 300), y = i ? 136 : 28;
        const Venue &v = VenueOf(StageOf(view.key[i]));
        ShowView(p, 16 - dx, y, 2, v.stage, 99);
        const bool named = v.country >= 0;
        Words(p, 108 - dx, y, named ? kCountries[v.country].name : v.name, kInk);
        Tiny(p, 108 - dx, y + 17, named ? v.name : v.time, kInk);
        if (named) {
            Tiny(p, 108 - dx, y + 28, v.time, kGrey);
        }
    }
    if (!view.one) {
        band();
    }
    if (bonus && t > 24) {
        Tiny(p, 24, 132, "An extra round for points. You can't lose the run here.", kGrey);
    }
    if (lit && view.picked < 0 && !view.one) {
        Tiny(p, 16, 209, view.kind ? "Pick who you fight next." : "Pick who you fight first.", kGrey);
    }
    g_sheet.Over(px.data(), true);
    Sized(px, pixels, width, height);
    return true;
}
// After a fight: whoever won, large, and what they say; of the player's own, how the game judged it
bool WinnerScreen(const cps3recomp::SoloWinner &view, uint32_t *pixels, int width, int height) {
    TakeShape();
    static std::vector<uint32_t> px;
    px.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    const Paper p{px.data()};
    const double t = view.page;
    if (t == 0) { // (out of the black after the fight)
        g_sheet.last.assign(px.size(), 0xFF000000u), g_sheet.frame = view.frame, g_sheet.kind = -1;
    }
    g_sheet.Come(view.frame, 4);
    constexpr double kFoot = 184;
    Halo(p, On(118, 86), 104, 64, view.page * 1.0, Clamp((t - 20) / 30));
    if (view.grade < 0) { // (nothing is judged: the one who lost, faded, looking on)
        if (const Portrayed *f = PortraitOf(view.loser)) {
            const double k = Quick((t - 12) / 20);
            const double at = On(130, 88) - (f->w - FaceOf(view.loser).x);
            const int left = Round((CutOff(*f) ? std::min(at, 0.0) : at) - (1 - k) * 330);
            for (int v = 0; v < f->h; v++) {
                for (int u = 0; u < f->w && k > 0; u++) {
                    if (const uint8_t d = f->dots[static_cast<size_t>(v) * f->w + u]) {
                        const uint32_t c = f->grey[d];
                        p.Dot(left + u, v, Pack(Mix({static_cast<int>(c & 255), static_cast<int>(c >> 8 & 255), static_cast<int>(c >> 16 & 255)}, kPaper, .62)));
                    }
                }
            }
        }
    }
    Aside(p, view.key, On(232, 190), 0, kFoot, Quick((t - 6) / 20), kHot, t - 30);
    const double band = Quick((t - 14) / 16);
    if (const Sprite *s = Find(kBig, "WINNER"); s && band > 0) {
        const double to = (s->w + 44) * band;
        p.Fill({{-1, 12}, {to + 23 * kLean, 12}, {to, 35}, {-1, 35}}, kInk);
        p.Put(*s, Round(20 - (1 - band) * (s->w + 44)), 14, kPaper);
    }
    if (view.mine && view.grade >= 0) {
        static constexpr const char *kMarks[] = {"ATTACK", "DEFENSE", "TECHNIQUE", "EXTRAS"};
        for (int i = 0; i < 4; i++) {
            const double k = Quick((t - 26 - i * 4) / 14);
            if (k <= 0) {
                continue;
            }
            const int y = 52 + i * 20, dx = Round((k - 1) * 220), full = std::clamp((view.marks[i] + 15) / 30, 0, 10), now = std::min(full, static_cast<int>((t - 40 - i * 4) / 2));
            Words(p, 16 + dx, y, kMarks[i], kInk);
            for (int b = 0; b < 10; b++) {
                p.Box(On(112, 104) + b * On(8, 5) + dx, y + 1, On(117, 106) + b * On(8, 5) + dx, y + 10, b < now ? kHot : kPale);
            }
        }
        if (const double k = Quick((t - 44) / 14); k > 0) {
            const int dx = Round((k - 1) * 220);
            Words(p, 16 + dx, 140, "SCORE", kInk);
            Words(p, On(112, 104) + dx, 140, std::to_string(view.score), kInk);
        }
        // (the grade: struck, as the versus' VS)
        static constexpr const char *kGrades = "GFEDCBAS";
        const int letter = std::min(view.grade / 3, 7), plus = letter == 7 ? 0 : view.grade % 3;
        if (const Sprite *s = Find(kBig, std::string("GRADE ") + kGrades[letter]); s && t >= 72) {
            const double hit = t - 72, grow = 5 * (1 - Quick(hit / 8)), y0 = 66 - grow, y1 = 132 + grow, half = s->w / 2.0 + 13 + plus * 5 + grow, lean = (y1 - y0) * kLean / 2, cx = On(246, 212);
            p.Fill({{cx - half + lean, y0}, {cx + half + lean, y0}, {cx + half - lean, y1}, {cx - half - lean, y1}}, hit < 4 ? kPaper : kInk);
            const int x = Round(cx) - s->w / 2 - plus * 5;
            p.Put(*s, x, 99 - s->h / 2, hit < 4 ? kInk : kPaper);
            for (int i = 0; i < plus; i++) {
                const int px0 = x + s->w + 4 + i * 11;
                p.Box(px0, 84, px0 + 8, 86, kHot);
                p.Box(px0 + 3, 81, px0 + 5, 89, kHot);
            }
            Tiny(p, On(226, 192), 56, "YOUR GRADE", kInk);
        }
    }
    const double up = kHigh - (kHigh - kFoot) * Quick((t - 4) / 12);
    p.Box(0, up, kWide, kHigh, kInk);
    int typed = static_cast<int>((t - 34) * 1.5); // (said letter by letter)
    std::vector<std::string> said(std::begin(view.words), std::end(view.words));
    if (kWide != kPageWide) { // (4:3: broken anew, on up to three lines)
        said = Broken(said[0] + (said[1].empty() ? "" : " " + said[1]), kWide - 24, [](const std::string &text) { return WordsWide(text, 1); });
    }
    const int step = said.size() > 2 ? 13 : 16, top = static_cast<int>(kFoot) + (said.size() > 2 ? 1 : 7), left = On(16, 12);
    for (int i = 0; i < static_cast<int>(said.size()); i++) {
        const std::string &line = said[static_cast<size_t>(i)];
        if (typed > 0) {
            Words(p, left, top + i * step, line.substr(0, static_cast<size_t>(typed)), kPaper, On(999, WordsWide(line, 2) > kWide - 24 ? 0 : 999));
        }
        typed -= static_cast<int>(line.size());
    }
    g_sheet.Over(px.data(), true);
    Sized(px, pixels, width, height);
    return true;
}
// ---- World Tour's talk ----
// A head cut from the big portrait, made small once (the life bars' little faces blown up looked broken: the user, 2026-12-31). Where each head is, by eye
const std::vector<uint32_t> &Bust(const std::string &key, bool right) {
    struct Head {
        const char *key;
        int x, y;
    };
    static constexpr Head kHeads[] = {{"gill", 240, 55}, {"alex", 140, 48}, {"ryu", 125, 48}, {"yun", 118, 45}, {"dudley", 125, 48}, {"necro", 150, 72}, {"hugo", 118, 58}, {"ibuki", 138, 72}, {"elena", 140, 48},
                                      {"oro", 118, 60}, {"yang", 115, 48}, {"ken", 140, 55}, {"sean", 158, 52}, {"urien", 140, 50}, {"gouki", 120, 58}, {"chunli", 122, 58}, {"makoto", 128, 66}, {"q", 135, 52},
                                      {"twelve", 135, 88}, {"remy", 128, 52}};
    static std::map<std::string, std::vector<uint32_t>> made;
    const auto [it, fresh] = made.try_emplace(key + (right ? ">" : "<"));
    std::vector<uint32_t> &out = it->second;
    if (!fresh) {
        return out;
    }
    out.assign(static_cast<size_t>(kBustWide) * kBustHigh, 0);
    const Portrayed *f = PortraitOf(key);
    const Head *head = std::find_if(std::begin(kHeads), std::end(kHeads), [&](const Head &h) { return key == h.key; });
    if (!f || head == std::end(kHeads)) {
        return out;
    }
    constexpr int kTall = 104, kAcross = (kTall * kBustWide + kBustHigh / 2) / kBustHigh; // (of the portrait's dots)
    const int x0 = std::clamp(head->x - kAcross / 2, 0, std::max(0, f->w - kAcross)), y0 = std::clamp(head->y - kTall / 2, 0, std::max(0, f->h - kTall));
    const auto weight = [](double x) { // (Lanczos, three lobes)
        x = std::fabs(x) * kPi;
        return x < 1e-9 ? 1.0 : x >= 3 * kPi ? 0.0 : 3 * std::sin(x) * std::sin(x / 3) / (x * x);
    };
    constexpr double kBy = static_cast<double>(kTall) / kBustHigh;
    for (int v = 0; v < kBustHigh; v++) {
        for (int u = 0; u < kBustWide; u++) {
            const double cx = (u + .5) * kAcross / kBustWide, cy = (v + .5) * kBy;
            double sum[3] = {}, all = 0, there = 0, box = 0;
            for (int y = std::max(0, static_cast<int>(cy - 3 * kBy)); y < std::min<double>(kTall, cy + 3 * kBy); y++) {
                for (int x = std::max(0, static_cast<int>(cx - 3 * kBy)); x < std::min<double>(kAcross, cx + 3 * kBy); x++) {
                    const bool in = x0 + x < f->w && y0 + y < f->h;
                    const uint8_t d = in ? f->dots[static_cast<size_t>(y0 + y) * f->w + x0 + x] : 0;
                    const uint32_t c = d ? f->own[d] : Pack(kInk);
                    const double w = weight((x + .5 - cx) / kBy) * weight((y + .5 - cy) / kBy);
                    for (int i = 0; i < 3; i++) {
                        sum[i] += w * (c >> (8 * i) & 255);
                    }
                    all += w;
                    if (std::fabs(x + .5 - cx) < kBy / 2 && std::fabs(y + .5 - cy) < kBy / 2) {
                        there += d != 0, box++;
                    }
                }
            }
            if (box > 0 && there / box > .5) {
                const auto one = [&](int i) { return static_cast<int>(std::clamp(sum[i] / all, 0.0, 255.0)); };
                out[static_cast<size_t>(v * kBustWide + (right ? kBustWide - 1 - u : u))] = Pack({one(0), one(1), one(2)});
            }
        }
    }
    return out;
}
int LowWidth(const std::string &text) {
    int w = -1;
    for (const char c : text) {
        const Sprite *s = Glyph(kLow, c);
        w += (s ? s->w : 5) + 1;
    }
    return std::max(w, 0);
}
constexpr int kTalkTop = 180, kTalkFoot = 219;
[[maybe_unused]] const bool g_selectReady = [] {
    cps3recomp::g_solo.selectScreen = SelectScreen;
    cps3recomp::g_solo.rivalsScreen = RivalsScreen;
    cps3recomp::g_solo.winnerScreen = WinnerScreen;
    return true;
}();
} // namespace

void DrawTalk(const cps3recomp::SoloTalk &o, uint32_t *pixels, int width, int height, std::vector<SDL_Rect> *panels) {
    if (o.key.empty() || height != kHigh) {
        return;
    }
    const int page = kWide;
    kWide = width; // (on the fight's own dots)
    const Paper p{pixels};
    constexpr int kLeft = 6;
    const int right = width - 6, h = Round((kTalkFoot - kTalkTop) * o.down), w = Round((right - kLeft - 1) * o.line);
    if (panels) {
        panels->push_back({kLeft, kTalkTop - 1, right - kLeft, kTalkFoot - kTalkTop + 1});
    }
    for (int y = kTalkTop; y < kTalkTop + h; y++) { // (dark, the stage just seen through it)
        for (int x = kLeft; x < right; x++) {
            uint32_t &to = pixels[static_cast<size_t>(y) * width + x];
            const auto mix = [&](int shift, int ink) { return static_cast<uint32_t>(Round((to >> shift & 255) * .22 + ink * .78)) << shift; };
            to = 0xFF000000u | mix(0, kInk.r) | mix(8, kInk.g) | mix(16, kInk.b);
        }
    }
    if (w > 0) {
        o.right ? p.Box(right - 1 - w, kTalkTop - 1, right - 1, kTalkTop - 1, kHot) : p.Box(kLeft, kTalkTop - 1, kLeft + w, kTalkTop - 1, kHot);
    }
    if (o.in > 0) {
        const int off = Round((1 - o.in) * 56), at = o.right ? right - 1 - kBustWide + off : kLeft + 1 - off;
        const auto &face = Bust(o.key, o.right);
        for (int v = std::max(0, kBustHigh - h); v < kBustHigh; v++) {
            for (int u = 0; u < kBustWide; u++) {
                if (const uint32_t c = face[static_cast<size_t>(v * kBustWide + u)]; c >> 24 && at + u >= kLeft && at + u < right) {
                    p.Dot(at + u, kTalkFoot - kBustHigh + v, c);
                }
            }
        }
        std::string name = BigName(o.key);
        std::replace(name.begin(), name.end(), '-', ' ');
        const int foot = kTalkTop + h;
        if (foot >= 195) {
            int x = o.right ? width - 63 - LowWidth(name) + off : 62 - off;
            for (const char c : name) {
                const Sprite *s = Glyph(kLow, c);
                if (s) {
                    p.Put(*s, x, 186, kHot, kHot, 0, 9999, kLeft, right);
                }
                x += (s ? s->w : 5) + 1;
            }
        }
        if (foot >= 212) {
            Tiny(p, o.right ? width - 63 - TinyWidth(o.text) + 1 + off : 62 - off, 204, o.text.substr(0, static_cast<size_t>(std::clamp<int>(o.letters, 0, static_cast<int>(o.text.size())))), kPaper);
        }
    }
    kWide = page;
}

std::vector<int16_t> Made(const cps3recomp::SoloBeep &o) {
    const Noise from = SoundOf({static_cast<Sound>(o.sound), o.beep ? 0 : -1});
    std::vector<int16_t> out;
    if (!from.frames || o.pitch <= 0) {
        return out;
    }
    size_t start = 0;
    double most = 1;
    if (o.beep) { // (from its strike on: it takes 27 ms to swell, so it came late [measured])
        const auto loud = [&](size_t i) { return std::fabs((from.samples[i * 2] + from.samples[i * 2 + 1]) / 2.0); };
        for (size_t i = 0; i < from.frames; i++) {
            most = std::max(most, loud(i));
        }
        while (start < from.frames && loud(start) <= .6 * most) {
            start++;
        }
    }
    const size_t frames = std::min(static_cast<size_t>(static_cast<double>(from.frames - start - 1) / o.pitch), o.beep ? size_t{2160} : size_t{480000}); // (a beep: 45 ms)
    const double gain = o.beep ? o.loud * 32767 / most : o.loud;
    for (size_t i = 0; i < frames; i++) {
        const double at = static_cast<double>(start) + static_cast<double>(i) * o.pitch, part = at - std::floor(at);
        const size_t n = std::min(static_cast<size_t>(at), from.frames - 2);
        const double edge = std::min({1.0, o.beep ? static_cast<double>(i) / 96 : 1.0, static_cast<double>(frames - i) / 384});
        for (size_t side = 0; side < 2; side++) {
            const double v = from.samples[n * 2 + side] * (1 - part) + from.samples[(n + 1) * 2 + side] * part;
            out.push_back(static_cast<int16_t>(std::clamp(v * gain * edge, -32767.0, 32767.0)));
        }
    }
    return out;
}

// ---- World Tour, a fight over: its goals, and the stamp slammed down on the paper ----
int Toured::Hits() const {
    return won ? kFirst + kEach * cps3recomp::TourCount(goals) + 10 + kFall : 0;
}
int Toured::Ready() const {
    return won ? Hits() + 26 : 26;
}
void DrawToured(const Toured &o, uint32_t *pixels, int width, int height) {
    TakeShape();
    static std::vector<uint32_t> px;
    px.assign(static_cast<size_t>(kWide) * kHigh, Pack(kPaper));
    const Paper p{px.data()};
    if (const Portrayed *f = PortraitOf(o.won ? "ken" : o.key)) { // (who won, from the right)
        int first = f->w;
        for (int v = 0; v < f->h; v++) {
            for (int c = 0; c < first; c++) {
                if (f->dots[static_cast<size_t>(v) * f->w + f->w - 1 - c]) {
                    first = c;
                }
            }
        }
        const int down = o.won ? kHigh - f->h : 0, x = kWide - On(200, 172) - first + Round((1 - Quick((o.t - 2) / 16)) * 220);
        for (int v = 0; v < f->h; v++) {
            for (int c = first; c < f->w; c++) {
                if (const uint8_t d = f->dots[static_cast<size_t>(v) * f->w + f->w - 1 - c]; d && x + c < kWide) {
                    p.Dot(x + c, down + v, f->own[d]);
                }
            }
        }
    }
    if (!o.won) { // (their art may be cut off at its top, so it begins at the page's: its flat foot is behind black, as at character select)
        p.Box(0, kHigh - 19, kWide, kHigh, kInk);
    }
    const int off = Round((1 - Quick(o.t / 14)) * 240);
    if (const Sprite *s = Find(kBig, o.won ? "YOU BEAT" : "YOU LOST TO")) {
        p.Put(*s, 12 - off, 10, kHot);
    }
    if (const Sprite *s = Find(kBig, BigName(o.key))) {
        p.Put(*s, 12 - off, 20, kInk);
    }
    const int count = cps3recomp::TourCount(o.goals), hit = o.Hits();
    if (o.won) {
        int nth = 0;
        for (int i = 0; i < 3; i++) {
            const bool got = o.goals >> i & 1;
            const double since = got ? o.t - Toured::kFirst - Toured::kEach * nth : -1;
            nth += got;
            const bool lit = since >= 0;
            const int y = 66 + i * 20, g = lit && since < 3 ? 2 : 0;
            p.Box(16 - g - off, y - 1 - g, 24 + g - off, y + 5 + g, lit ? kHot : kPale);
            Tiny(p, 34 - off, y, cps3recomp::kTourGoals[i], lit ? kInk : kGrey);
        }
        const Sprite *s = count ? Find(kBig, count == 1 ? "NICE!" : count == 2 ? "GREAT!" : "PERFECT!") : nullptr;
        const double k = o.t - (hit - Toured::kFall);
        if (s && k >= 0) { // (from four times its size, in whole steps: no dot is ever blurred)
            static constexpr int kSizes[] = {4, 3, 3, 2, 2};
            const int z = k < Toured::kFall ? kSizes[static_cast<size_t>(k)] : 1, cx = On(262, 214), cy = 98;
            for (int v = 0; v < s->h; v++) {
                for (int u = 0; u < s->w; u++) {
                    if (s->dots[v * s->w + u] != '.') {
                        const int x = cx - s->w * z / 2 + u * z, y = cy - s->h * z / 2 + v * z;
                        p.Box(x, y, x + z - 1, y + z - 1, kHot);
                    }
                }
            }
            if (const double j = o.t - hit; j >= 0 && j < 7) { // (ink thrown off its edges)
                for (int i = 0; i < 16; i++) {
                    const double a = i * 2.39996 + count, q = 1 + j * .09 + (i * 7 % 16) / 16.0 * .15;
                    const double x = cx + std::cos(a) * (s->w / 2.0 + 3) * q, y = cy + std::sin(a) * (s->h / 2.0 + 2) * q;
                    p.Box(x, y, x + (j < 4), y + (j < 4), kHot);
                }
            }
        }
    } else {
        size_t from = 0;
        for (int i = 0; from < o.words.size() && i < 2; i++) {
            const size_t end = std::min(o.words.find('\n', from), o.words.size());
            Tiny(p, 16 - off, 62 + i * 12, o.words.substr(from, end - from), i ? kGrey : kInk);
            from = end + 1;
        }
    }
    Rowed r;
    r.t = o.t - o.Ready() + 14, r.moved = o.moved, r.fired = o.fired, r.top = o.won ? 140 : 110, r.step = 21, r.wide = 178;
    Rowing(p, o.rows, o.at, r);
    if (o.t >= o.Ready() && o.at < static_cast<int>(o.rows.size())) {
        Tiny(p, 12, 211, o.rows[static_cast<size_t>(o.at)].help, o.won ? kGrey : kPaper);
    }
    if (o.won && o.t >= hit && o.t < hit + 6) { // (the paper jumps under it)
        static constexpr int kJumps[6][2] = {{0, 4}, {0, -3}, {1, 2}, {-1, -1}, {0, 1}, {0, 0}};
        const auto &by = kJumps[static_cast<size_t>(o.t - hit)];
        const std::vector<uint32_t> was = px;
        for (int y = 0; y < kHigh; y++) {
            for (int x = 0; x < kWide; x++) {
                const int fx = x - by[0], fy = y - by[1];
                px[static_cast<size_t>(y) * kWide + x] = fx >= 0 && fx < kWide && fy >= 0 && fy < kHigh ? was[static_cast<size_t>(fy) * kWide + fx] : Pack(kPaper);
            }
        }
    }
    if (o.on && o.fired < 99) {
        Dim(px, (o.fired - 24) / 14);
    }
    Sized(px, pixels, width, height);
}

} // namespace port::ui
