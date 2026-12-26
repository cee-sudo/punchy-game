// SPDX-License-Identifier: GPL-3.0-only
// solo: the Solo Edition's own menus: the main menu, pause, options and the move list. Drawn on the game's own pixel
// grid (the picture's width x 224), worked with the stick and the buttons. port::Menu holds it and hands it the presses while
// it is open; what it asks for (Do) the frontend and Port::SoloAct do. How it looks (places, gaps, colours) is read from
// solo_look.ini beside the program and read again whenever that file is saved, so it can be adjusted while the game runs.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../recomp-common/button_panel.h"
#include "../recomp-common/menu.h"

namespace port {

// The menus' presses out of what is held, by time (the menus' loop does not go at the game's 60 a second). A button let
// go for less than kBounce has not been let go: a switch can open and close again within one press. After a choice the
// next one counts only kSettle later, so one press never goes into a page and out of it again. Nothing repeats while
// held: a press is one step. For the menus only: the fights' buttons do not come through here.
class SoloPresses {
public:
    static constexpr uint64_t kBounce = 30, kSettle = 150; // (milliseconds)
    unsigned Step(unsigned down, uint64_t now) {
        constexpr unsigned kWays = recomp::kMenuUp | recomp::kMenuDown | recomp::kMenuLeft | recomp::kMenuRight;
        unsigned held = down;
        for (int i = 0; i < 32; i++) {
            const unsigned bit = 1u << i;
            if (down & bit) {
                m_seen[i] = now;
            } else if (m_held & bit && now - m_seen[i] < kBounce) {
                held |= bit;
            }
        }
        unsigned pressed = held & ~m_held;
        m_held = held;
        if (pressed & ~kWays) {
            if (m_chose && now - m_chose < kSettle) {
                pressed &= kWays;
            } else {
                m_chose = now;
            }
        }
        return pressed;
    }

private:
    uint64_t m_seen[32] = {}, m_chose = 0;
    unsigned m_held = 0;
};

class SoloMenu {
public:
    enum class Page { Main, Pause, Options, Game, Controls, Screen, Sound, Training, Sparring, Again, Continue, Moves, Confirm };
    enum class Do { None, Close, GoOn, Arcade, Training, Sparring, Restart, StartOver, Select, Title, Quit, Buttons, FullScreen };
    enum class Blip { None, Move, Choose, Back };

    void Open(Page page);
    void Close() {
        m_stack.clear();
        m_pending = Do::None;
    }
    bool IsOpen() const {
        return !m_stack.empty();
    }
    bool Leaving() const { return m_pending != Do::None && m_fadeFrom; } // (going dark, for what was chosen)
    bool OnTitle() const { // (the main menu, or a page reached from it: no fight behind)
        return IsOpen() && m_stack.front().page != Page::Pause && m_stack.front().page != Page::Again && m_stack.front().page != Page::Continue;
    }
    void Press(unsigned buttons); // (recomp::kMenu... bits)
    void Moves(); // the move list at once: over the fight (opened and closed by the same press) or the pause menu
    void Start();                 // Start: chooses in the main menu, goes back to the fight in pause
    // Each pass of the window's loop while it is open: what it now asks for; Dirty: it is to be drawn again
    Do Step(uint64_t milliseconds);
    bool Dirty() {
        const bool was = m_dirty;
        m_dirty = false;
        return was;
    }
    Blip TakeBlip() {
        const Blip was = m_blip;
        m_blip = Blip::None;
        return was;
    }
    void Draw(uint32_t *pixels, int width, int height) const; // (red in the low byte)
    static bool After(Page page) { // (the pages after a match)
        return page == Page::Again || page == Page::Continue;
    }
    // A sound as the sound chip would play it, stereo at its rate; `samples`: the chip's (Machine::Samples)
    static std::vector<int16_t> Sound(Blip blip, const uint8_t *samples, size_t size);

    // The button setup (recomp-common/button_panel.h), over the page it was opened from
    void DrawSetup(uint32_t *pixels, int width, int height, const recomp::sdl::ButtonSetup::View &view) const;

    bool fullScreen = false; // (the window's, as the frontend sees it)

private:
    struct Row {
        std::string label, value, help;
        std::function<void(int by)> change; // (a value: left and right, and choosing it)
        int level = -1; // (a slider: 0-10)
        Do act = Do::None;
        bool goes = false; // (to `page`)
        Page page = Page::Main;
        bool ask = false; // (a fight would be lost: asked first)
    };
    struct Place {
        Page page;
        int row = 0;
    };
    std::vector<Row> Rows(Page page) const;
    void Ask(Do what);
    void LoadLook();

    std::vector<Place> m_stack; // (the page open is the last)
    Do m_pending = Do::None, m_asked = Do::None;
    uint64_t m_now = 0, m_fadeFrom = 0, m_lookAt = 0, m_openedAt = 0;
    int m_fade = 0, m_drift = 0;
    // What moves in the picture, by when it began (the presses never wait for any of it): another row chosen, a page
    // coming in, a value changed
    uint64_t m_movedAt = 0, m_pageAt = 0, m_changedAt = 0;
    uint64_t m_introAt = 0; // (the main menu opened: its rays, its logo and its rows come in)
    int m_movedFrom = 0, m_changedBy = 0;
    bool m_pageBack = false, m_opened = false;
    // The picture before the page came (empty: black, or the fight), dissolved into the new one; what was drawn last
    std::vector<uint32_t> m_before;
    mutable std::vector<uint32_t> m_drawn;
    std::vector<uint32_t> m_scene; // (the main menu as it was before another row was chosen)
    bool m_sweeps = false;
    bool m_direct = false; // (the move list open without the pause menu: out of it is back to the fight)
    double Age(uint64_t since) const; // (milliseconds)
    void Came(bool back);
    std::string m_last; // (the last sparring match, in words)
    std::string m_winner, m_result; // (the match just over: who won, and the score in words)
    bool m_won = false;
    void DrawAfter(uint32_t *pixels, int width, int height) const;
    std::string m_mine[4]; // (whose portraits are in the main menu, by kMainFaces: Sparring's, Training's, Arcade's, Career's)
    int m_moves = 0; // (the character whose moves are shown)
    bool m_dirty = false;
    Blip m_blip = Blip::None;
};

} // namespace port
