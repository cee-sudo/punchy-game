// SPDX-License-Identifier: GPL-3.0-only
// solo: World Tour's fights (runtime/solo_tour.h has who, where and what they say). A fight is a sparring match (solo_sparring.cpp) with both fighters chosen for
// the player, begun on the stage: the entrances, the talk (solo_flow.cpp holds the match for it), the fight as ever, the second talk while the winner
// still stands there, then the page with the goals (port/solo_menu.cpp). Nothing here touches a round being fought.
#include "sfiii3.h"

#include "game.h"
#include "session.h"
#include "system.h"
#include "../../../cps3recomp/runtime/solo_tour.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace cps3recomp {
bool SparringOn(); // (solo_sparring.cpp)

namespace {
constexpr uint32_t kStep = 0x020154A9, kStepTimer = 0x020154A4; // (the match's step; a word, its frames left. Measured over whole matches, 2026-12-31)
constexpr int kOpen = 16, kSwap = 9, kShut = 12;                // (the box comes, the next one's face, it goes: the approved film, tools/worldtour/voices.py)
constexpr int kStays = 110;                                     // (a line said stands so long without a button)
constexpr uint16_t kButtons = kPunch1 | kPunch2 | kPunch3 | kKick1 | kKick2 | kKick3;

struct {
    bool on = false;
    int fight = 0;
    bool begun = false;     // the match is there
    int frames = 0;         // (of the way to it)
    int goals = 0;          // this match's
    int won = 0, lost = 0;  // rounds
    bool done = false;      // it is decided, and counted
    bool said = false;      // ... and the talk after it is over
    // the talk
    std::vector<TourLine> lines;
    int line = -1, t = 0;   // (-1: none on)
    bool shutting = false;
    uint16_t held = 0xFFFF;
} g;

std::array<int, kTourFights> g_best{}; // (goals reached in one fight, the most)
bool g_read = false;
std::string g_others; // (kept as they are: fights that are left out for now)
std::filesystem::path File() {
    return g_solo.recordings.empty() ? std::filesystem::path() : std::filesystem::u8path(g_solo.recordings).replace_filename("solo_tour.txt");
}
void Read() {
    if (g_read || File().empty()) {
        return;
    }
    g_read = true;
    std::ifstream in(File());
    std::string key;
    for (int best = 0; in >> key >> best;) {
        if (std::none_of(std::begin(kTour), std::end(kTour), [&](const TourFight &one) { return key == one.key; })) {
            g_others += key + ' ' + std::to_string(best) + '\n';
        }
        for (int i = 0; i < kTourFights; i++) {
            if (key == kTour[i].key) {
                g_best[static_cast<size_t>(i)] = std::clamp(best, 0, 3);
            }
        }
    }
}
void Keep(int fight, int count) {
    Read();
    int &best = g_best[static_cast<size_t>(fight)];
    if (count <= best) {
        return;
    }
    best = count;
    if (File().empty()) {
        return;
    }
    std::ofstream out(File());
    out << g_others;
    for (int i = 0; i < kTourFights; i++) {
        if (g_best[static_cast<size_t>(i)]) {
            out << kTour[i].key << ' ' << g_best[static_cast<size_t>(i)] << '\n';
        }
    }
}

// How high each talks, in Hz (chosen for the beeps, 2026-12-31); 0: Q, who says nothing
double Voice(const char *key) {
    static constexpr std::pair<const char *, double> kAll[] = {{"ken", 128}, {"alex", 98}, {"ryu", 104}, {"yun", 158}, {"yang", 146}, {"sean", 150}, {"dudley", 112}, {"remy", 118}, {"ibuki", 235}, {"makoto", 212},
                                                               {"chunli", 205}, {"elena", 222}, {"hugo", 66}, {"oro", 90}, {"necro", 140}, {"twelve", 110}, {"urien", 92}, {"gouki", 72}, {"gill", 94}};
    for (const auto &[name, hz] : kAll) {
        if (!strcmp(name, key)) {
            return hz;
        }
    }
    return 0;
}
// A line's letters: how many are there at frame `t` of it, whether one beeps on just that frame, and how long it all takes. Three frames a letter, a beep on every other
// one of a word and always on its first, a stop at a full stop
struct Told {
    int letters = 0, takes = 0;
    bool beep = false;
};
Told Telling(const char *text, int t) {
    Told out;
    int k = 0, inside = 0;
    for (const char *c = text; *c; c++) {
        const bool letter = !strchr(" .,!?", *c);
        out.letters += t >= k;
        out.beep |= letter && inside % 2 == 0 && t == k;
        inside = letter || *c == '\'' ? inside + 1 : 0;
        k += 3 + (strchr(".!?", *c) && c[1] == ' ' ? 10 : *c == ',' ? 6 : 0);
    }
    out.takes = k;
    return out;
}
double Off(double v) { // (off quickly, settling)
    v = 1 - std::clamp(v, 0.0, 1.0);
    return 1 - v * v * v;
}
void Say(int sound, double pitch, double loud, bool beep = false) {
    if (!FastForward() && !RunningAhead()) {
        g_solo.beeps.push_back({sound, static_cast<float>(pitch), static_cast<float>(loud), beep});
    }
}

void Begin(std::vector<TourLine> lines) {
    g.lines = std::move(lines), g.line = g.t = 0, g.shutting = false, g.held = 0xFFFF;
}
void Silence() {
    g.line = -1;
    SetTalk({});
}
// A frame of the talk; false once its box is gone. (Sounds, the menus' own: 0 Move, 1 Change, 8 Slide)
bool Talk(uint16_t pad) {
    const uint16_t pressed = pad & ~g.held & kButtons;
    g.held = pad;
    const TourLine &line = g.lines[static_cast<size_t>(g.line)];
    const auto key = [](const TourLine &l) { return l.me ? "ken" : kTour[g.fight].key; };
    SoloTalk box;
    box.key = key(line), box.text = line.text, box.right = !line.me;
    if (g.shutting) {
        const double q = static_cast<double>(g.t) / kShut;
        if (g.t++ == 0) {
            Say(8, .85, .20);
        }
        if (q >= 1) {
            Silence();
            return false;
        }
        box.letters = q < .3 ? 999 : 0, box.line = 1 - Off((q - .5) * 2), box.down = 1 - Off(q * 1.6 - .2), box.in = 1 - Off(q * 2.2);
        SetTalk(std::move(box));
        return true;
    }
    const int t = g.t - (g.line ? kSwap : kOpen); // (of the words)
    if (g.line == 0 && g.t == 0) {
        Say(8, 1, .30);
    } else if (g.line == 0 && g.t == 13) {
        Say(0, 1, .22);
    } else if (g.line && g.t == 4) {
        Say(1, 1, .30);
    }
    const Told told = Telling(line.text, t);
    box.line = box.down = box.in = 1;
    if (t < 0 && g.line == 0) {
        box.line = Off(g.t / 8.0), box.down = Off((g.t - 4) / 8.0), box.in = Off((g.t - 7) / 9.0);
    } else if (g.line && g.t < 5) { // (the one before goes)
        const TourLine &before = g.lines[static_cast<size_t>(g.line - 1)];
        box.key = key(before), box.text = before.text, box.right = !before.me, box.in = 1 - Off(g.t / 5.0);
        box.letters = 999;
    } else if (g.line && t < 2) {
        box.in = Off((t + 5) / 7.0);
    }
    if (!(g.line && g.t < 5)) {
        box.letters = t < 0 ? 0 : told.letters;
    }
    if (t >= 0 && told.beep) {
        if (const double hz = Voice(box.key.c_str()); hz > 0) {
            Say(0, std::max(.3, std::pow(hz / 230, .6)), .16, true);
        }
    }
    SetTalk(std::move(box));
    g.t++;
    if (t >= 0 && pressed && t < told.takes) { // (a button: all of it at once; another: the next one)
        g.t = told.takes + (g.line ? kSwap : kOpen);
    } else if ((pressed && t >= told.takes) || t > told.takes + kStays) {
        g.t = 0;
        if (g.line + 1 < static_cast<int>(g.lines.size())) {
            g.line++;
        } else {
            g.shutting = true;
        }
    }
    return true;
}
// Both fighters chosen and the way to the match gone, unseen (as solo_trials.cpp does it)
void OnTheWay(Machine &m) {
    SetFastForward(true);
    if (session::Booting()) {
        return;
    }
    const TourFight &one = kTour[g.fight];
    g.frames++;
    const bool press = g.frames % 16 < 3;
    if (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF) {
        m.players[0] = press ? kPunch1 : 0;
        m.players[1] = 0;
        return;
    }
    const uint8_t want[2] = {kTourKen, static_cast<uint8_t>(one.number)}, art[2] = {kTourKenArt, static_cast<uint8_t>(one.art)};
    for (int p = 0; p < 2; p++) {
        const uint8_t state = Ram8(sfiii3::kSelectState[p]);
        m.players[p] = 0;
        if (state == 0) {
            m.players[p] = press ? kStart : 0;
        } else if (state >= 2) {
            SetRam8(sfiii3::kChosen[p], want[p]);
            m.players[p] = state < 5 && press ? kPunch1 : 0;
            if (state == 4 && Ram8(sfiii3::kSelectArt[p]) != art[p]) {
                m.players[p] = press ? kDown : 0;
            }
        }
    }
}
} // namespace

bool TourOn() {
    return g.on && SparringOn();
}
// The fighters are being chosen by us: the menus' own character select keeps out of it
bool TourChooses() {
    return TourOn() && !g.begun;
}
void TourBegin(int fight) {
    g = {};
    g.on = true, g.fight = std::clamp(fight, 0, kTourFights - 1);
    g_solo.talking = g_solo.talkAfter = false;
    SetTalk({});
}
void TourEnd() {
    if (g.on) {
        g = {};
        g_solo.talking = g_solo.talkAfter = false;
        SetTalk({});
    }
}

void TourBeforeFrame(Machine &m) {
    if (static const char *asked = getenv("SOLO_TOUR"); asked && m.frame > 20) { // (the checks: that fight begun as the menu begins it)
        g_solo.tourFight = atoi(asked);
        asked = nullptr;
        g_solo.tour(m);
        return;
    }
    if (!TourOn()) {
        return;
    }
    const int state = Ram8(sfiii3::kMatchState), step = Ram8(kStep);
    if (!g.begun) {
        if (session::Booting() || state != 1) {
            OnTheWay(m);
            return;
        }
        g.begun = true;
        SetFastForward(false);
        g_solo.talking = true; // (held once both have made their entrance)
        Begin({kTour[g.fight].before[0], kTour[g.fight].before[1]});
        g.line = -1;
    }
    const bool ahead = RunningAhead();
    const int won = Ram8(sfiii3::kRoundsWon[0]), lost = Ram8(sfiii3::kRoundsWon[1]);
    if (!ahead && state == 1 && won + lost == 0 && (g.won || g.lost || g.done)) { // (the same match again: no talk, the fight at once)
        g.goals = g.won = g.lost = 0, g.done = g.said = false;
        g_solo.talking = g_solo.talkAfter = false;
        Silence();
    }
    if (!ahead && !g_solo.talkNow && state == 1 && g.line >= 0) { // (begun again in the middle of it)
        Silence();
    }
    if (g_solo.talkNow) {
        if (!ahead) {
            if (g.line < 0) {
                Begin({kTour[g.fight].before[0], kTour[g.fight].before[1]});
            }
            if (!Talk(m.players[0])) {
                g_solo.talking = false;
            }
        }
        m.players[0] = 0;
        return;
    }
    if (!ahead && (state == 2 || (state >= 3 && state <= 8)) && (won > g.won || lost > g.lost)) { // (a round is decided)
        g.won = won, g.lost = lost;
        if (won != lost && std::max(won, lost) >= 2) {
            g.done = true;
            g.goals = won > lost ? 1 | (lost == 0 ? 2 : 0) | (Ram8(sfiii3::kPlayer[0] + sfiii3::kLife) * 2 >= sfiii3::kFullLife ? 4 : 0) : 0;
            Keep(g.fight, TourCount(g.goals));
        }
    }
    g_solo.talkAfter = g.done && state >= 7; // (no bars, no points)
    if (g.done && !g.said && state == 7 && step == 2) { // (the winner has been called, and the game waits some fifty frames before it goes black: held there)
        SetRam8(kStepTimer, 0), SetRam8(kStepTimer + 1, 0x20);
        if (!ahead) {
            if (g.line < 0) {
                const TourFight &one = kTour[g.fight];
                g.goals ? Begin({one.won[0], one.won[1]}) : Begin({one.lost});
            }
            if (!Talk(m.players[0])) {
                g.said = true;
            }
        }
        m.players[0] = 0;
    }
}

void RegisterTour() {
    g_solo.tourOver = [] { return TourOn() && g.said; };
    g_solo.tourBest = [](int fight) {
        Read();
        return fight >= 0 && fight < kTourFights ? g_best[static_cast<size_t>(fight)] : 0;
    };
    g_solo.tourGoals = [] { return g.goals; };
    g_solo.tourOn = TourOn;
}

} // namespace cps3recomp
