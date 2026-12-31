// SPDX-License-Identifier: GPL-3.0-only
// solo: practice: more on the screen (read only): how a hit was blocked and how long the partner stays in the air (hit_details), how far an attack
// reached (reach_line), and the charge of charge moves (charge_readout)
#include "fight.h"
#include "game.h"
#include "session.h"
#include "sfiii3.h"
#include "system.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

// (solo: 2026-12-30: Peek16 reads only the board's copy, which is empty for main RAM in a native game: the hurt boxes the game moves
// between two pictures, and copies to 0x02069EFC on, read 0 there and were not drawn)
int sfiii3::BoxWord(uint32_t at) {
    return static_cast<int16_t>((at & 0x1FF80000u) == 0x02000000u ? cps3recomp::Ram16(at) : cps3recomp::Peek16(at));
}

namespace cps3recomp {
int WorldShift(); // (widescreen.cpp)
namespace {
    int32_t Long(uint32_t at) {
        return static_cast<int32_t>(Ram32(at));
    }
    int Word(uint32_t at) {
        return static_cast<int16_t>(Ram16(at));
    }

    // ---- How long the partner stays up: its height and its speed upwards (16.16), the speed's change measured from the frame before ----
    int AirLeft() {
        static int32_t speedWas = 0, pull = 0;
        const uint32_t p = sfiii3::kPlayer[1];
        const int32_t speed = Long(p + 0x80);
        if (Ram16(p + sfiii3::kDoing) != 1 || Word(p + sfiii3::kY) <= 0) {
            speedWas = speed, pull = 0;
            return 0;
        }
        if (speed < speedWas) {
            pull = speed - speedWas;
        }
        speedWas = speed;
        if (pull >= 0 || Ram8(p + sfiii3::kFreeze) != 0) {
            return 0;
        }
        int64_t y = Long(p + sfiii3::kY), v = speed;
        int frames = 0;
        while (y > 0 && frames < 200) {
            v += pull, y += v, frames++;
        }
        return frames;
    }

    // ---- How far player 1's attack reached, and by how much it missed ----
    struct Reach {
        int far = 0, gap = 0, shown = 0, x = 0, y = 0; // (gap: from the end of the attack to the other's nearest hurt box)
        bool live = false, touched = false, right = false; // (x, y, right: from where: the line stays there)
    } g_reach;
    template <typename F>
    void EachBox(uint32_t record, uint32_t offset, int count, F f) {
        const uint32_t at = Ram32(record + offset);
        for (int n = 0; at && n < count; n++) {
            const int left = sfiii3::BoxWord(at + n * 8), width = sfiii3::BoxWord(at + n * 8 + 2);
            if (width) {
                f(left, width);
            }
        }
    }
    void ReachStep() {
        Reach &r = g_reach;
        const uint32_t me = sfiii3::kPlayer[0], other = sfiii3::kPlayer[1];
        int far = 0;
        EachBox(me, sfiii3::kAttackBoxes, 4, [&](int left, int) { far = std::max(far, -left); }); // (a box is kept as the sprites are drawn, facing left)
        const bool attacks = Ram16(me + sfiii3::kDoing) == 4 && far > 0;
        if (attacks) {
            if (!r.live) {
                r = {};
                r.gap = 1 << 20;
            }
            r.live = true, r.shown = 120;
            r.far = std::max(r.far, far), r.x = Word(me + sfiii3::kX), r.y = Word(me + sfiii3::kY);
            const bool right = r.right = Ram8(me + sfiii3::kFacing) != 0, itsRight = Ram8(other + sfiii3::kFacing) != 0;
            for (const uint32_t list : {sfiii3::kHurtBoxes, sfiii3::kHurtBoxes2}) {
                EachBox(other, list, 4, [&](int left, int width) {
                    const int x = Word(other + sfiii3::kX), from = itsRight ? x - left - width : x + left;
                    const int away = right ? from - Word(me + sfiii3::kX) : Word(me + sfiii3::kX) - (from + width);
                    r.gap = std::min(r.gap, away - far);
                });
            }
        } else {
            r.live = false;
            r.shown -= r.shown > 0;
        }
        if (static const bool told = getenv("SOLO_RECORDS") != nullptr; told && r.shown == 119) {
            fprintf(stderr, "\ndetail: reach %d gap %d touched %d\n", r.far, r.gap, r.touched);
        }
        if (r.shown && Ram8(me + sfiii3::kCancelHit)) {
            r.touched = true;
        }
    }

    // ---- Charge: each charge move has a count from 42 down to 0 while its direction is held, then 255: ready (measured 2026-12-30 with all six
    // who have them; player 1's) ----
    struct Charge {
        int who;
        uint32_t back, down;
    };
    constexpr Charge kCharges[] = {{1, 0x02025A49, 0x02025A2D}, {9, 0x02025A11, 0x020259D9}, {13, 0x020259D9, 0x020259F5},
                                   {16, 0, 0x020259D9}, {18, 0x020259D9, 0}, {20, 0x020259F5, 0x020259D9}};
    constexpr int kFull = 42;
} // namespace

void DetailsHud(std::vector<HudLine> &lines, std::vector<HudBox> &boxes) {
    const Machine *m = TheMachine();
    const uint32_t me = sfiii3::kPlayer[0], other = sfiii3::kPlayer[1];
    if (!m) {
        return;
    }
    if (FeatureOn("hit_details")) {
        static int blocked = 0, shown = 0;
        static fight::Doing was = fight::Doing::Free;
        const fight::Doing now = session::Now(1);
        if (now == fight::Doing::GuardStun && was != now) {
            blocked = (m->players[1] & kDown) ? 1 : 0, shown = 120; // (never in the air: the game has no guard there)
            if (getenv("SOLO_RECORDS")) {
                fprintf(stderr, "\ndetail: blocked %d, kind %d, which %d\n", blocked, Ram8(other + sfiii3::kBlocking), Ram16(other + sfiii3::kWhich));
            }
        }
        was = now;
        if (shown > 0) {
            shown--;
            lines.push_back({0.97f, 0.30f, 1, blocked ? "BLOCKED CROUCHING" : "BLOCKED STANDING", 120, 200, 255});
        }
        const int air = AirLeft();
        if (static const bool told = getenv("SOLO_RECORDS") != nullptr; told && air) {
            fprintf(stderr, "\ndetail: frame %llu air %d\n", static_cast<unsigned long long>(m->frame), air);
        }
        if (air > 0) {
            char text[32];
            snprintf(text, sizeof(text), "IN THE AIR %d", air);
            lines.push_back({0.97f, 0.36f, 1, text, 255, 210, 80});
        }
    }
    if (FeatureOn("reach_line")) {
        ReachStep();
        const Reach &r = g_reach;
        if (r.shown > 0) {
            char text[48];
            const bool missed = !r.live && !r.touched && r.gap > 0 && r.gap < 400;
            snprintf(text, sizeof(text), missed ? "REACH %d   MISSED BY %d" : "REACH %d", r.far, r.gap);
            lines.push_back({0.5f, 0.30f, 0, text, 255, 150, 60});
            const int px = r.x - Word(sfiii3::kCameraX) + m->PictureWidth() / 2 - WorldShift();
            const int py = Video::kHeight - (r.y - Word(sfiii3::kCameraY)) - 23;
            const bool right = r.right;
            boxes.push_back({right ? px : px - r.far, py + 2, r.far, 2, 255, 120, 0, 255});
            boxes.push_back({right ? px + r.far - 1 : px - r.far, py - 4, 2, 8, 255, 120, 0, 255});
        } else {
            char text[32];
            snprintf(text, sizeof(text), "APART %d", std::abs(Word(other + sfiii3::kX) - Word(me + sfiii3::kX)));
            lines.push_back({0.5f, 0.30f, 0, text});
        }
    }
    if (FeatureOn("bar_numbers")) { // (health out of 160; the bars full, and how far the next one is)
        for (int p = 0; p < 2; p++) {
            const int life = static_cast<int8_t>(Ram8(sfiii3::kPlayer[p] + sfiii3::kLife)), full = Ram8(sfiii3::kMaxGauge[p]);
            char text[48];
            snprintf(text, sizeof(text), "HEALTH %d", std::max(static_cast<int>(static_cast<uint8_t>(life)) > 160 ? 0 : static_cast<int>(static_cast<uint8_t>(life)), 0));
            lines.push_back({p ? 0.97f : 0.03f, 0.23f, p ? 1 : -1, text});
            snprintf(text, sizeof(text), "SUPER %d OF %d  %d/%d", Ram8(sfiii3::kMeterCount[p]), Ram8(sfiii3::kMaxMeterCount[p]), Ram8(sfiii3::kGauge[p]), full);
            lines.push_back({p ? 0.97f : 0.03f, 0.87f, p ? 1 : -1, text});
        }
    }
    if (FeatureOn("charge_readout") && Ram16(me + 0x3C0) == 16) { // (Chun-Li's kicks: five presses of one button bring them; what the game has counted, and how long it keeps that. Addresses: Grouflon's script)
        const int left = Ram8(0x020259F3);
        const int counts[3] = {Ram8(0x02025A03), Ram8(0x02025A05), Ram8(0x02025A07)};
        const char *names[3] = {"LK", "MK", "HK"};
        for (int k = 0; k < 3; k++) {
            if (counts[k] > 0 && counts[k] < 32) {
                char text[32];
                snprintf(text, sizeof(text), "%s %d  RESETS IN %d", names[k], counts[k], left);
                lines.push_back({0.03f, 0.62f + 0.055f * static_cast<float>(k), -1, text});
            }
        }
    }
    if (FeatureOn("charge_readout")) {
        const int who = Ram16(me + 0x3C0);
        static int over[2] = {};
        int which = 0;
        for (const Charge &c : kCharges) {
            if (c.who != who) {
                continue;
            }
            float y = FeatureOn("bar_numbers") ? 0.74f : 0.80f; // (over the numbers)
            for (const auto &[name, at] : {std::pair{"BACK", c.back}, std::pair{"DOWN", c.down}}) {
                if (!at) {
                    continue;
                }
                const int left = Ram8(at);
                const bool ready = left == 0 || left > kFull;
                const int done = ready ? kFull : kFull - left;
                int &more = over[which++]; // (held on past ready)
                more = ready ? std::min(more + 1, 999) : 0;
                lines.push_back({0.03f, y, -1, name, static_cast<uint8_t>(ready ? 96 : 255), static_cast<uint8_t>(ready ? 230 : 255), static_cast<uint8_t>(ready ? 120 : 255)});
                const int x = static_cast<int>(0.03f * static_cast<float>(m->PictureWidth())) + 34, top = static_cast<int>(y * Video::kHeight) + 1;
                boxes.push_back({x, top, kFull + 2, 7, 20, 20, 22, 255});
                if (done) {
                    boxes.push_back({x + 1, top + 1, done, 5, static_cast<uint8_t>(ready ? 96 : 255), static_cast<uint8_t>(ready ? 230 : 150), static_cast<uint8_t>(ready ? 120 : 40), 255});
                }
                if (ready) {
                    char text[16];
                    snprintf(text, sizeof(text), "+%d", more);
                    lines.push_back({static_cast<float>(x + kFull + 6) / static_cast<float>(m->PictureWidth()), y, -1, text, 96, 230, 120});
                }
                y += 0.055f;
            }
        }
    }
}
} // namespace cps3recomp
