// SPDX-License-Identifier: GPL-3.0-only
// solo: how the main menu and the pages reached from it look and move (the user's design, 2026-12-28; drawn first as a mockup: assets/solo/ui).
// SoloMenu (solo_menu.h) says which page and row; everything here is time: ticks, 60 a second. Nothing can be pressed faster than it
// moves (the user, 2026-12-28): Busy says until when.
#pragma once

#include "../runtime/game.h"

#include <SDL3/SDL_rect.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace port::ui {

constexpr int kHigh = 224;
// (the page's width in the game's own dots, one 1.286 times taller than wide: 512 on a wide page (ENHANCED), 384 on a 4:3 one (OG: "the entirety of the UI", the user, 2026-12-30). TakeShape sets it)
inline int kWide = 512;
void TakeShape();                                                        // (as the player's setting says; asked before anything is drawn)
constexpr int kPageWide = 512;
template <typename T> T On(T wide, T narrow) { return kWide == kPageWide ? wide : narrow; } // (where something stands, on each of them)

struct Rgb {
    int r, g, b;
};

// A row that can be chosen, and what it is set to: words, a loudness in ten blocks (`level`), or a few letters all of them seen (`letters`)
struct Line {
    std::string label, help, value;
    bool sets = false; // (left and right change it)
    int level = -1;
    std::vector<std::string> letters;
    int at = 0;
    int stage = -1; // (a place: its number in kSoloStages, its picture shown under the rows)
};

// The sounds that go with it: real recordings, cut by assets/solo/ui/sounds.py into a file beside the portraits (solo_sounds.bin)
enum class Sound { Move, Change, Choose, Back, Start, Turn, Cog, Dot, Slide, Chain, Enter, Land }; // (Enter: the main menu's own buttons, with weight; Land: the name's band, as the program begins)
struct Noise {
    const int16_t *samples = nullptr; // (stereo, 48000 a second)
    size_t frames = 0;
};
struct Heard {
    Sound sound;
    int take = -1; // (which of its variations; -1: each time the next)
};
Noise SoundOf(Heard what); // (nothing without the file)

void Between(uint32_t *pixels, int width, int height); // (the menu closed, character select not there yet: the menu's last picture; come from World Tour, the ring of dots, going on with the music)

// A page over a fight (pause and what is reached from it, the match over): paper from the left with a leaning edge, the fight darker behind.
// Times in ticks since
struct Overlaid {
    struct Move {
        std::string name, input;
        int y = 0;
        bool head = false;
    };
    std::string title, help, result, words, fighter; // (result: beside the title; words: two lines under the rows)
    std::vector<Line> rows;
    std::vector<Move> moves;
    std::vector<std::string> groups; // (instead of a title: side by side at the top, `group` the one shown; the first of the rows is theirs)
    int group = 0;
    std::function<void(uint32_t *px, int x, int y, const std::string &input)> input; // (draws how a move is done, on the picture of kWide x kHigh)
    int at = 0, way = 0, wide = 200;
    bool full = false; // (the paper over the whole picture: pause and its pages; the match over leaves the winner's face)
    double from = -200; // (how wide the page before was)
    double shown = 99, page = 99, moved = 99, nudged = 99, turned = 99; // (turned: another fighter's moves)
    static int Wide(bool moves, bool values, bool roomy);
};
void DrawOverlaid(const Overlaid &page, uint32_t *pixels, int width, int height);
// World Tour: its talk over the fight, its sounds, and the page after a fight (the user's design, 2026-12-31)
void DrawTalk(const cps3recomp::SoloTalk &talk, uint32_t *pixels, int width, int height, std::vector<SDL_Rect> *panels = nullptr);
std::vector<int16_t> Made(const cps3recomp::SoloBeep &beep); // (stereo, 48000 a second)
struct Toured {
    bool won = false;
    std::string key;             // (who was fought)
    int goals = 0;               // bits: kTourGoals
    std::string words;           // lost: what hurt the most, two lines
    std::vector<Line> rows;
    int at = 0;
    double t = 0, moved = 99, fired = 99; // ticks since the page came, since another row, since one was chosen
    bool on = false;             // ... and that is another fight: the page goes black
    static constexpr int kFirst = 24, kEach = 13, kFall = 5, kGoes = 40; // (the first goal, each next, the stamp's way down; how long it takes to leave)
    int Hits() const;            // when the stamp strikes
    int Ready() const;           // when there is something to choose
};
void DrawToured(const Toured &page, uint32_t *pixels, int width, int height);
void DrawBars(const cps3recomp::SoloBars &bars, uint32_t *pixels, int width, int height, std::vector<SDL_Rect> *panels = nullptr); // (a drill, over the fight)

class Show {
public:
    void Say(Sound sound, int take = -1) {
        m_said.push_back({sound, take});
    }
    std::vector<Heard> TakeSounds() { // (since the last time)
        return std::exchange(m_said, {});
    }
    enum class Page { Main, Tour, Training, Sparring, Practice, Trials, Options, Quit, Arcade };

    void Open();                          // (the main menu, come from nowhere: its buttons slide in)
    bool Tick(uint64_t now);              // the clock; true: there is a new picture
    void Go(Page page, int button = -1);  // to a page (button: the main menu's or the choice's that was pressed: it blinks first)
    void Groups(std::vector<std::string> names, int at) { // (Options: its pages' names, side by side at the top; the first of its rows is theirs)
        if (!names.empty()) {
            m_names = std::move(names), m_name = at;
        }
    }
    void Rows(std::vector<Line> rows, int at); // what the page has now; called after every press
    void Nudge(int way);                  // a setting changed, that way
    bool Busy() const {                   // (something is still on its way: no press is taken)
        return static_cast<double>(m_now) < m_busy;
    }
    bool Arriving() const {               // (... and it is a whole page, not a step on one)
        return Busy() && m_arriving;
    }
    void Fire();                          // the chosen row blinks: something is about to begin

    // World Tour: the countries, and in one its maps
    void Turn(int across, int down);
    bool MapsOpen() const {
        return m_mapsOpen;
    }
    void OpenMaps();
    void ShutMaps();
    void Slide(int by);
    void Leave(); // (a map is chosen: it blinks, folds up, and the globe goes where the fighter will stand)
    static constexpr int kLeaves = 84; // (... in so many ticks)
    void Begin(int fight); // (the globe comes to where that one is; before it is gone to)
    int Fight() const; // (whose map is shown: kTour)

    void Beat(double pulses) { // (how far its music has come, in pulses, one to a bar; under 0: none is heard, and the pulse keeps its own time)
        m_music = pulses;
    }
    void Draw(uint32_t *pixels, int width, int height); // (red in the low byte)

    static std::string StageName(int index);
    static std::string StageHelp(int index);

private:
    struct Ball {
        double x, y, r;
    };
    struct Move { // (a number on its way)
        double from = 0, to = 0, began = 0, takes = 1;
        int kind = 0; // (0 soft at both ends, 1 off quickly and a long settling, 2 the whirl)
    };
    double At(const Move &m) const;
    Ball BallNow() const;
    void BallTo(Ball to, double wait, double takes);
    double LonNow() const;
    double Sway() const;
    double SolidNow() const;
    void LineTo(int country, double when);
    double Since(double t) const {
        return static_cast<double>(m_now) - t;
    }
    void Off();
    void Wait(double until, bool arriving) {
        m_busy = until, m_arriving = arriving;
    }
    // (the pictures' parts)
    void Picture();
    static Ball Home() { // (the globe's place on the main menu)
        return {On(470.0, 352.0), 200, 92};
    }
    void Globe();
    void Calls();
    void City();
    void Chrome();
    void Head();
    void Choice();
    void List(const std::vector<Line> &rows, int at, double t, bool now);

    void Listen(); // (what moves and is heard: the cog's ticks, the first country's dot, the bag's chain)

    std::vector<Heard> m_said;
    double m_lastMark = 0, m_lastTick = -99;
    double m_opened = -999; // (when the menu was made)
    size_t m_bornSaid = 99; // (how many of the beginning's sounds are out)
    double m_born = -999; // (the program just begun: the menu puts itself together from then)
    uint64_t m_clock = 0, m_now = 0;
    bool m_started = false, m_fresh = true;
    std::vector<uint32_t> m_px;

    Page m_page = Page::Main, m_scene = Page::Main; // (scene: which of the big things is there: Main, Tour, Options, Training, Quit, Arcade)
    int m_button = -1;                              // (the main menu's that was pressed)
    double m_busy = 0;
    bool m_arriving = false;
    double m_blinkEnd = -99;                        // (a pressed button blinks until then)
    bool m_off = true;                              // (... and what it leads to has set off)
    // How far each is in, in the mockup's own frames: 24 not at all. They run back faster than they come
    double m_chrome = 24, m_cog = 24, m_bag = 24, m_cogGo = 0, m_bagGo = 24;
    int m_mainAt = 0, m_mainWas = -1;
    double m_mainMoved = -99;

    std::vector<Line> m_rows, m_old; // (old: the page before's, leaving)
    bool m_newPage = true, m_oldList = false;
    int m_oldRow = 0, m_at = 0, m_was = -1, m_way = 0, m_barsHot = -1;
    double m_moved = -99, m_nudged = -99, m_rowsIn = 0, m_oldFrom = 0, m_oldAt = -99, m_fired = -99, m_headIn = 0, m_headOut = -99, m_oldTitleFrom = 0, m_barsIn = 0, m_barsOut = -99;
    std::vector<std::string> m_names;
    int m_name = 0;
    bool m_oldNamed = false; // (the page before had them)
    std::string m_title, m_oldTitle;

    // the globe
    Ball m_home = Home(), m_ballFrom = m_home, m_ballTo = m_home;
    double m_ballBegan = -99, m_ballTakes = 1;
    double m_lon = 48, m_lonAt = 0;    // (free on the main menu: where it was when, turning on from there)
    Move m_turn;                       // (World Tour's)
    double m_leaves = -999; // (... when it begins to, after its blink)
    Move m_shrink;
    Move m_aside;                      // (the globe out of the way, to the right)
    Move m_lean;                       // (a little further round while its maps are shown)
    double m_tourGo = 0, m_solidFrom = 0, m_solidAt = -999;
    bool m_solidUp = false, m_touring = false, m_greeted = false;
    double m_music = -1;
    double m_beat = 0, m_beatFix = 0, m_beatFrom = 0, m_beatTo = 0;
    int m_country = 0;
    struct Call {
        int country = -1;
        double when = 0;
    } m_call, m_oldCall;
    double m_callCut = -99, m_callHad = 0;
    bool m_mapsOpen = false;
    double m_mapsAt = -99, m_mapsShut = -99;
    int m_map = 0, m_mapWas = 0, m_mapWay = 0;
    double m_mapSlid = -99;
    int m_maps[16] = {}; // (the map last looked at in each country)
};

} // namespace port::ui
