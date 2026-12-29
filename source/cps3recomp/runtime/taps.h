// SPDX-License-Identifier: GPL-3.0-only
// solo: the player's own taps out of what is held, for the menus and character select (never in a fight). An arcade stick's
// worn switch or turbo gives 2-3 presses of one button 40-60 ms apart for one tap (measured on the user's, 2026-12-25): the
// same button again within `chatter` of its last press is not a tap. Everything else is, however fast, and each button for
// itself: two fingers in turn are two taps. (Something that presses faster still, without end: a tap every `most`.)
#pragma once

#include <cstdint>

namespace cps3recomp {

class Taps {
public:
    Taps(uint64_t chatter, uint64_t most) : m_chatter(chatter), m_most(most) {}
    // What is held of the taps that count. `now` in the unit of the two above; asked again for the same time, the same answer
    unsigned Held(unsigned down, uint64_t now) {
        now += 1u << 20; // (nothing pressed for long as it begins)
        if (now != m_now) {
            m_now = now;
            for (int i = 0; i < 32; i++) {
                const unsigned bit = 1u << i;
                if (!(down & bit)) {
                    m_on &= ~bit;
                } else if (!(m_down & bit)) {
                    if (now - m_pressed[i] > m_chatter || now - m_counted[i] >= m_most) {
                        m_on |= bit;
                        m_counted[i] = now;
                    }
                    m_pressed[i] = now;
                }
            }
            m_down = down;
        }
        return down & m_on;
    }
    unsigned Ahead(unsigned down) const { // (a frame run ahead: nothing kept of it)
        return down & (m_on | ~m_down);
    }

private:
    uint64_t m_chatter, m_most, m_now = 0, m_pressed[32] = {}, m_counted[32] = {};
    unsigned m_down = 0, m_on = 0;
};

// The stick through a list, at one speed on every screen (the user, 2026-12-28): a push is a step at once, held it goes on after
// kFirst, then every kNext. Milliseconds, or frames of them
class Steps {
public:
    static constexpr uint64_t kFirst = 250, kNext = 83;
    explicit Steps(uint64_t unit = 1) : m_first(kFirst / unit), m_next(kNext / unit) {}
    unsigned Step(unsigned ways, uint64_t now) {
        const unsigned fresh = ways & ~m_ways;
        const bool again = ways && !fresh && now >= m_due;
        if (fresh || again) {
            m_due = now + (fresh ? m_first : m_next);
        }
        m_ways = ways;
        return fresh ? fresh : again ? ways : 0;
    }

private:
    uint64_t m_first, m_next, m_due = 0;
    unsigned m_ways = 0;
};

} // namespace cps3recomp
