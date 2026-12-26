// SPDX-License-Identifier: GPL-3.0-only
// solo: the sound behind the pause menu: the game's, its highs taken off while the menu is open. The filter closes and opens
// again smoothly, so neither is heard as a step; wide open it is out of the way: every sample as the game made it
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace port {

class PauseFilter {
public:
    // Samples left and right in turn, at `rate`; `closed`: towards the muffled sound, else back to the plain one
    void Run(int16_t *samples, size_t frames, bool closed, double rate) {
        constexpr double kPi = 3.14159265358979, kOpen = 16000, kClosed = 750, kCloseTime = 0.25, kOpenTime = 0.35; // (Hz, seconds)
        for (size_t i = 0; i < frames; i++) {
            m_at = std::clamp(m_at + (closed ? 1 / kCloseTime : -1 / kOpenTime) / rate, 0.0, 1.0);
            if (m_at <= 0) {
                m_low[0] = m_low[1] = m_band[0] = m_band[1] = 0;
                m_until = 0;
                if (!closed) {
                    return; // (open: the rest as it is)
                }
                continue;
            }
            if (m_until-- <= 0) { // (its shape anew every few samples, evenly by ear on the way)
                m_until = 15;
                m_g = std::tan(kPi * std::min(kOpen * std::pow(kClosed / kOpen, m_at), rate * 0.45) / rate);
            }
            constexpr double kQuieter = 0.22; // (closed: a little further back too, 2 dB)
            constexpr double kDamp = 1.41421356; // (no peak at the cutoff)
            const double a = 1 / (1 + m_g * (m_g + kDamp)), wet = std::min(1.0, m_at * 8);
            for (int side = 0; side < 2; side++) {
                int16_t &s = samples[i * 2 + side];
                const double in = s, high = in - m_low[side], band = a * m_band[side] + m_g * a * high, low = m_low[side] + m_g * band;
                m_band[side] = 2 * band - m_band[side];
                m_low[side] = 2 * low - m_low[side];
                s = static_cast<int16_t>(std::lround(std::clamp((in + (low - in) * wet) * (1 - kQuieter * m_at), -32768.0, 32767.0)));
            }
        }
    }
    bool Open() const {
        return m_at <= 0;
    }
    void Reset() {
        *this = {};
    }

private:
    double m_at = 0, m_g = 0, m_low[2] = {}, m_band[2] = {}; // (m_at: 0 open - 1 closed)
    int m_until = 0;
};

// From one screen's sound to the next: down with the picture as it goes dark, up again after it; and where what was heard
// has to end at once (the board started afresh, a state put back), its last moment again, backwards and dying away, so it
// rings out where it was cut
class Seam {
public:
    void Run(int16_t *samples, size_t frames, bool leaving, double rate) {
        constexpr double kDown = 0.16, kUp = 0.35; // (seconds)
        for (size_t i = 0; i < frames; i++) {
            m_level = std::clamp(m_level + (leaving ? -1 / kDown : 1 / kUp) / rate, 0.0, 1.0);
            for (int side = 0; side < 2; side++) {
                int16_t &s = samples[i * 2 + side];
                if (m_level < 1) {
                    s = static_cast<int16_t>(std::lround(s * m_level * m_level));
                }
                m_last[m_next++ % kKept] = s;
            }
        }
    }
    // What was heard is over: its end, into `out`. What comes next comes in softly
    void Cut(std::vector<int16_t> &out) {
        const size_t frames = std::min(m_next, kKept) / 2;
        for (size_t i = 0; i < frames; i++) {
            const double left = 1 - static_cast<double>(i) / static_cast<double>(frames), loud = left * left;
            for (size_t side = 0; side < 2; side++) {
                out.push_back(static_cast<int16_t>(std::lround(m_last[(m_next - 2 * (i + 1) + side) % kKept] * loud)));
            }
        }
        m_next = 0;
        m_level = 0;
    }

private:
    static constexpr size_t kKept = 2 * 14000; // (samples: about a third of a second)
    std::vector<int16_t> m_last = std::vector<int16_t>(kKept);
    size_t m_next = 0;
    double m_level = 1;
};

} // namespace port
