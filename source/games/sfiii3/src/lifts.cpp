// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// 3rd Strike's hooks (cps3recomp/runtime/lift.h). Each names the routine's address and the hash of its code
// (tools/lifthash.py on the deciphered program), so it runs only on the code it was written for.
// solo: SF3comp's readable rewrites of the fight, the computer player and the stages are not in this edition: every
// fight runs the game's own code, read from the player's ROM. Nor are its rewrites of the drawing and the sound driver:
// the picture and the sound are made from what the game's code gives the video and sound chips (machine.cpp).
#include "game.h"
#include "lift.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <deque>
#include <vector>

namespace cps3recomp {

namespace {
    // 06000528: the vertical blank's interrupt, once a frame. (A demonstration of a hook, and a debugging aid:
    // SFIII3_VBLANKS=1 says every 600th, counted only for the message.)
    void VerticalBlank(Guest &) {
        static const bool say = getenv("SFIII3_VBLANKS") != nullptr;
        static unsigned long long count = 0;
        if (say && ++count % 600 == 0) {
            fprintf(stderr, "vertical blanks: %llu\n", count);
        }
    }
} // namespace

// A source file's lifts registered (debugging aid, SFIII3_LIFTS_ONLY=NAME,NAME: only those, to check a rewrite that the
// others call)
// Whether a lift of that name is registered (SFIII3_LIFTS_ONLY: only those it names)
bool GameLiftWanted(const char *name) {
    const char *only = getenv("SFIII3_LIFTS_ONLY");
    return !only || (std::string(",") + only + ",").find(std::string(",") + name + ",") != std::string::npos;
}

void RegisterGameLifts(const Lift *lifts, size_t count) {
    if (const char *only = getenv("SFIII3_LIFTS_ONLY")) {
        static std::deque<std::vector<Lift>> kept;
        std::vector<Lift> &some = kept.emplace_back();
        const std::string names = std::string(",") + only + ",";
        for (size_t n = 0; n < count; n++) {
            if (names.find(std::string(",") + lifts[n].name + ",") != std::string::npos) {
                some.push_back(lifts[n]);
            }
        }
        RegisterLifts(some.data(), some.size());
    } else {
        RegisterLifts(lifts, count);
    }
}

void RegisterLayers(); // (solo_layers.cpp)

void RegisterLifts3rdStrike() {
    RegisterLayers();
    AddHook("VerticalBlank", 0x06000528, 8, 0xF41697FE6C5AEE4Dull, VerticalBlank);
}

} // namespace cps3recomp
