// SPDX-License-Identifier: GPL-3.0-only
// solo: practice: what the partner answers with, by the move's name (fight.h, DummyOptions::answer), and how many frames until it can move again
#include "fight.h"
#include "game.h"
#include "session.h"
#include "sfiii3.h"
#include "system.h"

#include "../../../cps3recomp/port/solo_moves.inc"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace cps3recomp {
namespace {
    // (by the character's number in its record)
    constexpr const char *kKeys[] = {"gill", "alex", "ryu", "yun", "dudley", "necro", "hugo", "ibuki", "elena", "oro", "yang", "ken", "sean", "urien", "gouki", "gouki", "chunli", "makoto", "q", "twelve", "remy"};
    constexpr const char *kPlain[] = {"THROW", "LOW KICK", "JUMP AWAY", "BACK DASH"};
    constexpr int kMoves = 5, kSuper = 11; // (dummy_answer: 0 the recording, 1-4 kPlain, 5-10 the move list's, 11 the super art chosen, 12 on kMore)
    constexpr const char *kMore[] = {"JUMP IN", "HIGH JUMP IN", "HIGH JUMP AWAY", "DASH IN", "OVERHEAD", "SWEEP", "LOW MEDIUM KICK", "LOW HEAVY PUNCH", "HEAVY PUNCH", "LIGHT PUNCH", "PARRY"};

    const port::SoloMove *MoveOf(int which) {
        const int number = Ram16(sfiii3::kPlayer[1] + 0x3C0);
        if (number < 0 || number >= static_cast<int>(std::size(kKeys))) {
            return nullptr;
        }
        for (const auto &c : port::kSoloCharacters) {
            if (strcmp(c.key, kKeys[number])) {
                continue;
            }
            const port::SoloMove *m = which == kSuper ? &c.supers[std::min<int>(Ram8(sfiii3::kArt[1]), 2)] : which >= kMoves && which < kSuper ? &c.moves[which - kMoves] : nullptr;
            const bool can = m && m->name && m->input && strcmp(m->input, "automatic"); // (Gill's getting up again is no button)
            return can ? m : nullptr;
        }
        return nullptr;
    }

    // Player 2's charge moves nearly ready: it cannot know that it will be hit, so it has not held back or down for long enough. The counts are the
    // six characters' of solo_details.cpp, player 2's 0x620 on (measured 2026-12-30)
    void Charged() {
        for (uint32_t at = 0x02025FF9; at <= 0x02026069; at += 0x1C) {
            if (const uint8_t left = Ram8(at); left > 2 && left <= 42) {
                SetRam8(at, 2);
            }
        }
    }

    // What it holds, frame by frame; `press`: the frame the button comes, which is to be the first it can move on
    std::vector<uint16_t> Answer(int which, uint16_t towards, uint16_t away, size_t &press) {
        std::vector<uint16_t> out;
        const auto hold = [&](int dir, uint16_t buttons, int frames) {
            const uint16_t side = dir % 3 == 0 ? towards : dir % 3 == 1 ? away : uint16_t{0}, high = dir >= 7 ? kUp : dir <= 3 ? kDown : uint16_t{0};
            out.insert(out.end(), static_cast<size_t>(frames), static_cast<uint16_t>(side | high | buttons));
        };
        press = 0;
        switch (which) {
        case 1: hold(5, kPunch1 | kKick1, 3); return out;
        case 2: hold(2, kKick1, 3); return out;
        case 3: hold(7, 0, 6); return out;
        case 4: hold(4, 0, 2), hold(5, 0, 2), press = out.size(), hold(4, 0, 3); return out;
        case 12: hold(9, 0, 6), hold(5, 0, 14), hold(5, kKick3, 3); return out; // (kicks on the way down)
        case 13: hold(2, 0, 3), press = out.size(), hold(9, 0, 6); return out;
        case 14: hold(2, 0, 3), press = out.size(), hold(7, 0, 6); return out;
        case 15: hold(6, 0, 2), hold(5, 0, 2), press = out.size(), hold(6, 0, 3); return out;
        case 16: hold(5, kPunch2 | kKick2, 3); return out;
        case 17: hold(2, kKick3, 3); return out;
        case 18: hold(2, kKick2, 3); return out;
        case 19: hold(2, kPunch3, 3); return out;
        case 20: hold(5, kPunch3, 3); return out;
        case 21: hold(5, kPunch1, 3); return out;
        case 22: hold(6, 0, 2); return out;
        default: break;
        }
        const port::SoloMove *m = MoveOf(which);
        if (!m) {
            return out;
        }
        const std::string in = m->input;
        const auto has = [&](const char *what) { return in.find(what) != std::string::npos; };
        const bool punch = has("+ P") || has("mash P");
        const int strong = which == kSuper ? 0 : FeatureValue("dummy_answer_strength"); // (0 the heavy one, light, medium, EX: two at once, which needs some of the super bar)
        const uint16_t light = punch ? kPunch1 : kKick1;
        const uint16_t button = has("PPP") ? kPunch1 | kPunch2 | kPunch3 : static_cast<uint16_t>(strong == 1 ? light : strong == 2 ? light << 1 : strong == 3 ? light << 1 | light << 2 : light << 2);
        if (in.rfind("mash", 0) == 0) {
            for (int n = 0; n < 8; n++) {
                hold(5, button, 2), hold(5, 0, 2);
            }
            press = 16;
            return out;
        }
        if (in.rfind("charge", 0) == 0) {
            Charged();
            hold(1, 0, 6), press = out.size(), hold(has("charge D") ? 8 : 6, button, 3);
            return out;
        }
        const bool air = in.rfind("in air", 0) == 0;
        if (air) { // (the jump is what comes first; the motion as it rises)
            hold(9, 0, 4), hold(5, 0, 12);
        }
        std::vector<int> way;
        if (has("720")) {
            way = {6, 2, 4, 8, 6, 2, 4, 8}; // (eight frames: the shortest guard is ten)
        } else if (has("360")) {
            way = {6, 3, 2, 1, 4, 7, 8};
        } else if (has("QCF x2")) {
            way = {2, 3, 6, 2, 3, 6};
        } else if (has("QCF")) {
            way = {2, 3, 6};
        } else if (has("QCB")) {
            way = {2, 1, 4};
        } else if (has("HCF")) {
            way = {4, 1, 2, 3, 6};
        } else if (has("HCB")) {
            way = {6, 3, 2, 1, 4};
        } else if (has("DP")) {
            way = {6, 2, 3};
        } else {
            return out;
        }
        for (size_t i = 0; i + 1 < way.size(); i++) {
            hold(way[i], 0, way.size() > 5 ? 1 : 2); // (the long ones quickly: they must be done before the shortest stun is, ten frames; a turn would jump)
        }
        press = air ? 0 : out.size();
        hold(way.back(), button, 3);
        if (has("mash")) {
            for (int n = 0; n < 8; n++) {
                hold(5, 0, 3), hold(5, button, 3);
            }
        }
        return out;
    }

    std::string NameOf(int which);
    // Frames until player 2 can move again, 0 as it can (-1: not known). Hit or guarding, the game counts them down itself (kRecoveryTime, once
    // the hit's freeze is over). Getting up it does not: each way up is an animation of a fixed length,
    // learned the first time it is seen
    int RecoversIn() {
        static uint16_t anim = 0;
        static int age = 0;
        static bool counted = false, reeled = false;
        // (kept beside the recordings: a line each, the animation and its length)
        const std::filesystem::path file = g_solo.recordings.empty() ? std::filesystem::path() : std::filesystem::u8path(g_solo.recordings).replace_filename("solo_getups.txt");
        static std::map<uint16_t, int> lengths = [&] {
            std::map<uint16_t, int> read;
            std::ifstream in(file);
            for (int which = 0, length = 0; !file.empty() && in >> which >> length;) {
                read[static_cast<uint16_t>(which)] = length;
            }
            return read;
        }();
        const uint32_t me = sfiii3::kPlayer[1];
        const uint16_t now = Ram16(me + sfiii3::kAnimation + 2);
        const fight::Doing doing = session::Now(1);
        if (static const bool told = getenv("SOLO_RECORDS") != nullptr; told) { // (testing: each thing it does, for how many frames; `which` from 16: a special move)
            static int last = -1, frames = 0;
            static const int each = getenv("SOLO_ANSWER_EACH") ? atoi(getenv("SOLO_ANSWER_EACH")) : 0; // (every answer in turn, for so many frames)
            static int ran = 0;
            if (each && ran % 110 == 0 && Ram16(me + sfiii3::kDoing) == 0 && Ram16(sfiii3::kPlayer[0] + sfiii3::kDoing) == 0 && Ram16(me + sfiii3::kY) == 0 && Ram16(sfiii3::kPlayer[0] + sfiii3::kY) == 0) {
                SetRam16(sfiii3::kPlayer[0] + sfiii3::kX, 460), SetRam16(me + sfiii3::kX, 560); // (the same places each time)
            }
            if (each && ran++ % each == 0) {
                static const int from = getenv("SOLO_ANSWER_FROM") ? atoi(getenv("SOLO_ANSWER_FROM")) : 1;
                const int next = (ran / each + from - 1) % (kSuper + static_cast<int>(std::size(kMore))) + 1;
                SetFeatureValue("dummy_answer", next);
                fprintf(stderr, " %d |\nanswer %d %s\n", frames, next, NameOf(next).c_str());
                last = -1;
            }
            const int state = static_cast<int>(doing) * 1000 + Ram16(me + sfiii3::kDoing) * 100 + Ram16(me + sfiii3::kWhich);
            if (state != last) {
                fprintf(stderr, " %d |", frames);
                fprintf(stderr, "[life %d %d bars %d %d stun %d/%d]", Ram8(sfiii3::kPlayer[0] + sfiii3::kLife), Ram8(me + sfiii3::kLife), Ram8(sfiii3::kMeterCount[0]), Ram8(sfiii3::kMeterCount[1]), Ram8(sfiii3::kStunMost[1] + 6), Ram8(sfiii3::kStunMost[1]));
                fprintf(stderr, "%d,%d,%d", state / 1000, Ram16(me + sfiii3::kDoing), Ram16(me + sfiii3::kWhich));
                last = state, frames = 0;
            }
            frames++;
        }
        const bool reeling = doing == fight::Doing::HitStun || doing == fight::Doing::GuardStun || doing == fight::Doing::Held;
        if (!reeling) {
            if (reeled && !counted && age > 10 && doing == fight::Doing::Free) {
                if (int &length = lengths[anim]; length != age + 1) {
                    length = age + 1;
                    if (!file.empty()) {
                        std::ofstream(file, std::ios::app) << anim << " " << length << "\n";
                    }
                }
            }
            reeled = counted = false, anim = now, age = 0;
            return doing == fight::Doing::Free ? 0 : -1;
        }
        if (!reeled || now != anim) {
            anim = now, age = 0, counted = false;
        } else {
            age++;
        }
        reeled = true;
        const int left = Ram8(me + sfiii3::kRecoveryTime);
        if (Ram8(me + sfiii3::kFreeze) != 0) {
            return -1;
        }
        if (left) {
            counted = true;
        }
        if (counted) {
            // (measured: what is pressed on the 0 comes out with no frame in between; one later leaves one free. Ryu, Chun-Li and Q stay in their
            // guard two frames longer than the count: 23 and 18 where the others have 21 and 16, all nineteen measured 2026-12-30)
            static int past = 0;
            const int who = Ram16(me + 0x3C0), more = doing == fight::Doing::GuardStun && (who == 2 || who == 16 || who == 18) ? 2 : 0;
            past = left ? 0 : past + 1;
            return left ? left + more : std::max(more + 1 - past, 0);
        }
        const auto known = lengths.find(now);
        return known != lengths.end() && known->second > age ? known->second - age : -1;
    }

    std::string NameOf(int which) {
        if (which >= 1 && which < kMoves) {
            return kPlain[which - 1];
        }
        if (which > kSuper) {
            return which - kSuper <= static_cast<int>(std::size(kMore)) ? kMore[which - kSuper - 1] : "";
        }
        const port::SoloMove *m = MoveOf(which);
        std::string name = m ? m->name : "";
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
        return name;
    }
    [[maybe_unused]] const bool g_ready = [] {
        g_solo.answerName = NameOf;
        return true;
    }();
} // namespace

void SoloAnswers(fight::DummyOptions &options) {
    options.answer = Answer;
    options.recoversIn = RecoversIn;
}
} // namespace cps3recomp
