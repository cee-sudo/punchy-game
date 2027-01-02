// SPDX-License-Identifier: GPL-3.0-only
// solo: the menus, on the game's own pixel grid, worked with the stick and the buttons. The main menu and the pages reached from it are
// drawn by solo_ui.h (the user's design, 2026-12-28); those over a fight (pause, move list, match over) by its DrawOverlaid.
// Every page is a list of rows, all of them in SoloMenu::Rows: a new page or setting is a line there. port::Menu holds it and hands it
// the presses while it is open; what it asks for (Do) the frontend and Port::SoloAct do.
// (The styled ones before them: git tag menus-before-rebuild)
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../recomp-common/button_panel.h"
#include "../recomp-common/menu.h"
#include "../runtime/taps.h"
#include "solo_ui.h"

namespace port {

// The menus' presses out of what is held, by the clock (the menus' loop does not go at the game's 60 a second). Every tap counts,
// as fast as the player likes (runtime/taps.h: but for a switch's own false ones). A button held is one press; a direction held goes on, at the speed of every
// screen (Steps). For the menus only: the fights' buttons do not come through here.
class SoloPresses {
public:
    unsigned Step(unsigned down, uint64_t now) {
        constexpr unsigned kWays = recomp::kMenuUp | recomp::kMenuDown | recomp::kMenuLeft | recomp::kMenuRight;
        const unsigned held = m_taps.Held(down, now), pressed = held & ~m_held & ~kWays;
        m_held = held;
        return pressed | m_steps.Step(held & kWays, now);
    }

private:
    cps3recomp::Taps m_taps{68, 150}; // (milliseconds)
    cps3recomp::Steps m_steps;
    unsigned m_held = 0;
};

class SoloMenu {
public:
    enum class Page { Main, Tour, Maps, Training, Sparring, Practice, Trials, Options, Pause, Partner, Recording, Answers, Levels, Screen, Moves, Again, Toured, Continue, Confirm, Buttons, Picture, Colour, Sound, Practising, Machine, Fun };
    enum class Do { None, Close, GoOn, Arcade, Training, Sparring, Trial, Tour, Globe, TrialShow, ClearSlot, Restart, StartOver, Record, Select, Title, Quit, FullScreen };
    enum class Blip { None, Move, Choose, Back };

    void Open(Page page);
    void OpenGlobe(); // (the main menu, and at once World Tour)
    void Close() {
        m_stack.clear();
        m_pending = Do::None;
    }
    bool IsOpen() const {
        return !m_stack.empty();
    }
    bool OnTitle() const { // (the main menu, or a page reached from it: no fight behind)
        return IsOpen() && m_stack.front().page != Page::Pause && m_stack.front().page != Page::Again && m_stack.front().page != Page::Toured && m_stack.front().page != Page::Continue;
    }
    Do TakeAhead() { // (a run asked for, the menu still on its way out: begun behind it)
        const Do what = m_ahead;
        m_ahead = Do::None;
        return what;
    }
    void Press(unsigned buttons); // (recomp::kMenu... bits)
    void Moves();                 // the move list at once: over the fight (opened and closed by the same press) or the pause menu
    void Start();                 // Start: chooses in the main menu, goes back to the fight in pause
    Do Step(); // Each pass of the window's loop while it is open: what it now asks for
    bool Dirty() { // (it is to be drawn again)
        const bool was = m_dirty;
        m_dirty = false;
        return was;
    }
    Blip TakeBlip() {
        const Blip was = m_blip;
        m_blip = Blip::None;
        return was;
    }
    std::vector<ui::Heard> TakeSounds() { // (the main menu's and its pages')
        return m_show.TakeSounds();
    }
    void Beat(double pulses) { // (solo_ui.h)
        m_show.Beat(pulses);
    }
    void Draw(uint32_t *pixels, int width, int height) const; // (red in the low byte)
    // A sound as the sound chip would play it, stereo at its rate; `samples`: the chip's (Machine::Samples)
    static std::vector<int16_t> Sound(Blip blip, const uint8_t *samples, size_t size);
    // The buttons' page: the attack a new button is asked for (0 to 5: light, medium, heavy punch, then the kicks; 6 to 9: up, down, left, right; -1 none), and when it has come (or not)
    int Asking() const {
        return IsOpen() ? m_asking : -1;
    }
    void Asked(bool given);
    std::function<std::string(int attack)> buttonName; // (what each is set to now, on what the player last touched)

    bool fullScreen = false; // (the window's, as the frontend sees it)

private:
    struct Row {
        std::string label, help, value;
        int level = -1, stage = -1, at = 0; // (how solo_ui.h shows it: Line)
        std::vector<std::string> letters;
        std::function<void(int by)> change; // (a setting: left and right, and choosing it)
        Do act = Do::None;
        bool goes = false; // (to `page`)
        Page page = Page::Main;
        bool ask = false; // (a fight would be lost: asked first)
        int asks = -1;    // (an attack, its button asked for)
    };
    struct Place {
        Page page;
        int row = 0;
    };
    std::vector<Row> Rows(Page page) const;
    mutable int m_group = 0, m_optionGroup = 0; // (practice's pause menu and Options: which of their pages is shown, as it was left)
    void Go(Page page);
    void Back();
    void Show();                  // (the main menu's pages: what is on them now, to solo_ui.h)
    void Later(Do what, int ticks); // (asked for once a button has blinked)
    void PressTitle(unsigned buttons);

    void Clock();
    bool Still(); // (over a fight: a page or a step still on its way)
    struct Over { // (the pages over a fight: when what began, in ticks; 0: not)
        uint64_t shown = 0, pageAt = 0, movedAt = 0, nudgedAt = 0, turnedAt = 0;
        Page page = Page::Pause;
        size_t deep = 0;
        int way = 0, wide = 200;
        double from = -140;
    } m_over;
    mutable ui::Show m_show;
    Page m_shown = Page::Main;
    uint64_t m_ticks = 0, m_laterAt = 0;
    Do m_later = Do::None, m_ahead = Do::None;
    unsigned m_next = 0; // (pressed while a step was still moving: done when it is there. One, not more)
    bool m_wasFull = false;
    int m_asking = -1;

    // World Tour, a fight over (ui::DrawToured)
    ui::Toured Tour() const;
    int NextFight() const;
    void StepTour();
    void PressTour(unsigned buttons);
    uint64_t m_tourAt = 0, m_tourMoved = 0, m_tourFired = 0;
    int m_tourHeard = 0;

    std::vector<Place> m_stack; // (the page open is the last)
    Do m_pending = Do::None, m_asked = Do::None;
    Blip m_blip = Blip::None;
    std::string m_result; // (the match just over, in words)
    int m_moves = 0;      // (the character whose moves are shown)
    bool m_dirty = false, m_direct = false; // (direct: the move list open without the pause menu, out of it is back to the fight)
};

} // namespace port
