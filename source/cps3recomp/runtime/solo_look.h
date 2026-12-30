// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the Third Strike: Solo Edition contributors
// solo: what the pages under Options' ADVANCED do to the picture's colours and to the speed (port/solo_menu.cpp has the rows)
#pragma once
#include "game.h"

#include <algorithm>
#include <array>

namespace cps3recomp {
// A setting shown as ten blocks whose middle, 5, is the picture as it is. (A default is always choice 0: so 0 is the middle, and it goes round)
inline int LookLevel(const char *name) { // (0 to 10)
    return (std::clamp(FeatureSetting(name), 0, 10) + 5) % 11;
}
inline void SetLookLevel(const char *name, int level) {
    SetFeatureValue(name, (level + 6) % 11);
}

// The picture's colours changed as COLOUR says: twelve numbers, for red, green and blue how much of each colour it takes and how much more.
// False: nothing is changed
inline bool SoloLook(float *out) {
    const int look = FeatureSetting("solo_tint"), blind = FeatureSetting("solo_blind");
    const int bright = LookLevel("solo_bright") - 5, contrast = LookLevel("solo_contrast") - 5, strong = LookLevel("solo_vivid") - 5, warm = LookLevel("solo_warm") - 5;
    if (!look && !blind && !bright && !contrast && !strong && !warm) {
        return false;
    }
    using Row = std::array<float, 4>;
    using Way = std::array<Row, 3>;
    Way all = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    const auto then = [&all](const Way &next) {
        Way made{};
        for (size_t r = 0; r < 3; r++) {
            for (size_t c = 0; c < 4; c++) {
                made[r][c] = next[r][0] * all[0][c] + next[r][1] * all[1][c] + next[r][2] * all[2][c] + (c == 3 ? next[r][3] : 0);
            }
        }
        all = made;
    };
    const auto each = [&](float r, float g, float b, float more) { then({{{r, 0, 0, more}, {0, g, 0, more}, {0, 0, b, more}}}); };
    const auto grey = [&](float keep) { // (1: as it is, 0: grey, more: stronger)
        const float r = .299f * (1 - keep), g = .587f * (1 - keep), b = .114f * (1 - keep);
        then({{{r + keep, g, b, 0}, {r, g + keep, b, 0}, {r, g, b + keep, 0}}});
    };
    if (blind) {
        // (what such eyes do not see, moved into the colours they do: sight as measured by Machado, Oliveira and Fernandes, 2009)
        static constexpr float kSees[3][3][3] = {{{.367322f, .860646f, -.227968f}, {.280085f, .672501f, .047413f}, {-.011820f, .042940f, .968881f}},  // green
                                                 {{.152286f, 1.052583f, -.204868f}, {.114503f, .786281f, .099216f}, {-.003882f, -.048116f, 1.051998f}}, // red
                                                 {{1.255528f, -.076749f, -.178779f}, {-.078411f, .930809f, .147602f}, {.004733f, .691367f, .303900f}}}; // blue
        const size_t k = static_cast<size_t>(std::clamp(blind, 1, 3) - 1);
        const float moved[3][3] = {{k == 2 ? 1.f : 0.f, 0, k == 2 ? .7f : 0.f}, {k == 2 ? 0.f : .7f, 1, k == 2 ? .7f : 0.f}, {k == 2 ? 0.f : .7f, 0, k == 2 ? 0.f : 1.f}};
        Way shift{};
        for (size_t r = 0; r < 3; r++) {
            for (size_t c = 0; c < 3; c++) {
                shift[r][c] = r == c ? 1.f : 0.f;
                for (size_t i = 0; i < 3; i++) {
                    shift[r][c] += moved[r][i] * ((i == c ? 1.f : 0.f) - kSees[k][i][c]);
                }
            }
        }
        then(shift);
    }
    if (strong) {
        grey(1 + static_cast<float>(strong) * (strong > 0 ? .16f : .2f));
    }
    if (warm) {
        const float w = static_cast<float>(warm) * .05f;
        each(1 + std::max(w, 0.f) * .3f + std::min(w, 0.f), 1 - std::abs(w) * .25f, 1 - std::max(w, 0.f) - std::min(w, 0.f) * .3f, 0);
    }
    switch (look) {
    case 1: grey(1.35f), each(1.08f, 1.08f, 1.08f, -.04f); break;                                         // vivid
    case 2: grey(.8f), each(.82f, .82f, .82f, .08f); break;                                               // soft
    case 3: grey(0); break;                                                                               // black and white
    case 4: grey(0), each(1.05f, .87f, .66f, 0); break;                                                   // old photo
    case 5: grey(0), each(.42f, .62f, .10f, .05f); break;                                                 // green screen: a hand-held's
    case 6: grey(0), each(1.0f, .62f, .12f, 0); break;                                                    // amber screen
    default: break;
    }
    if (contrast) {
        const float c = 1 + static_cast<float>(contrast) * (contrast > 0 ? .12f : .1f);
        each(c, c, c, .5f * (1 - c));
    }
    if (bright) {
        const float b = static_cast<float>(bright);
        bright > 0 ? each(1 + b * .08f, 1 + b * .08f, 1 + b * .08f, b * .025f) : each(1 + b * .15f, 1 + b * .15f, 1 + b * .15f, 0);
    }
    for (size_t r = 0; r < 3; r++) {
        std::copy(all[r].begin(), all[r].end(), out + r * 4);
    }
    return true;
}

// How fast the game goes, 1: as the arcade's. PRACTICE's in practice, JUST FOR FUN's in every other fight; the fights themselves are the same,
// step by step
inline double SoloSpeed() {
    static constexpr double kPractice[] = {1, .9, .8, .7, .6, .5, .25}, kFun[] = {1, 1, 1, 1.15, 1.3, 1.5};
    if (!g_solo.matchState || !g_solo.matchState()) { // (character select always at its own speed)
        return 1;
    }
    if (TheGame().inTraining && TheGame().inTraining()) {
        return kPractice[std::clamp(FeatureSetting("solo_speed"), 0, 6)];
    }
    return kFun[std::clamp(FeatureSetting("solo_tempo"), 0, 5)];
}
} // namespace cps3recomp
