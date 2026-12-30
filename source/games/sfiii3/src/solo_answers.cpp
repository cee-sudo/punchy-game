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
    constexpr int kMoves = 5, kSuper = 11; // (dummy_answer: 0 the recording, 1-4 kPlain, 5-10 the move list's, 11 the super art chosen)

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
            // (not those done in the air, held back for first, or of several parts)
            const bool can = m && m->name && m->input && strncmp(m->input, "in air", 6) && strncmp(m->input, "charge", 6) && strncmp(m->input, "Timed", 5);
            return can ? m : nullptr;
        }
        return nullptr;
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
        default: break;
        }
        const port::SoloMove *m = MoveOf(which);
        if (!m) {
            return out;
        }
        const std::string in = m->input;
        const auto has = [&](const char *what) { return in.find(what) != std::string::npos; };
        const bool punch = has("+ P") || has("mash P");
        const uint16_t button = has("PPP") ? kPunch1 | kPunch2 | kPunch3 : punch ? kPunch3 : kKick3; // (the hard one)
        if (in.rfind("mash", 0) == 0) {
            for (int n = 0; n < 8; n++) {
                hold(5, button, 2), hold(5, 0, 2);
            }
            press = 16;
            return out;
        }
        std::vector<int> way;
        if (has("720")) {
            way = {6, 3, 2, 1, 4, 7, 6, 3, 2, 1, 4, 7, 8};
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
            hold(way[i], 0, way.size() > 7 ? 1 : 2);
        }
        press = out.size();
        hold(way.back(), button, 3);
        if (has("mash")) {
            for (int n = 0; n < 8; n++) {
                hold(5, 0, 3), hold(5, button, 3);
            }
        }
        return out;
    }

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
            return left; // (measured: what is pressed on the 0 comes out with no frame in between; one later leaves one free)
        }
        const auto known = lengths.find(now);
        return known != lengths.end() && known->second > age ? known->second - age : -1;
    }

    std::string NameOf(int which) {
        if (which >= 1 && which < kMoves) {
            return kPlain[which - 1];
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
