// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// 3rd Strike in widescreen: the picture gets 64 columns on each side (the renderer draws the stage's tilemaps on into
// them), and in a fight the camera is kept 64 columns further from each end of the stage than the game keeps it, so
// that the wider picture never shows past the stage's ends. So the corners come 64 columns sooner than on the board.
#include "game.h"
#include "lift.h"
#include "program.h"
#include "sfiii3.h"
#include "state.h"
#include "system.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace cps3recomp {

namespace {
    constexpr int kMargin = 64;
    struct State {
        int16_t left = 0, right = 0;     // the stage's own camera limits, as the game set them
        int16_t setLeft = 0, setRight = 0; // what they were made
    } g;

    int16_t Word(uint32_t address) {
        return static_cast<int16_t>(Ram16(address));
    }
    // solo: 4:3 fights (Advanced, SCREEN SHAPE): from the black after versus to the black before the winner's screen; our own screens stay wide
    bool Boxed() {
        const uint8_t state = Ram8(sfiii3::kMatchState);
        return FeatureSetting("solo_shape") == 1 && state != 0 && !(state >= 9 && Ram8(sfiii3::kMatchState + 2) != 0);
    }
    void SetWord(uint32_t address, int16_t value) {
        SetRam16(address, static_cast<uint16_t>(value));
    }
} // namespace

// Invisible walls (widescreen_walls): the camera's limits left as the game sets them, so play is the board's; the picture
// is kept on the stage near its ends by drawing the world off centre (Machine::worldShiftNow): its middle is the
// camera's, held between the limits brought in by the margin
// solo: whether the picture is a wide one now
bool WideNow() {
    return FeatureOn("widescreen") && !Boxed();
}

int WorldShift() {
    if (!WideNow() || !FeatureOn("widescreen_walls")) {
        return 0;
    }
    const bool fighting = (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF);
    const int camera = Word(sfiii3::kCameraX), left = Word(sfiii3::kCameraLeft[0]), right = Word(sfiii3::kCameraRight[0]);
    Machine *m = TheMachine();
    if (!fighting || right - left <= 2 * kMargin || (m && m->StageBoard())) {
        return 0;
    }
    const int middle = std::clamp(camera, left + kMargin, right - kMargin);
    return middle - camera;
}

// solo: the same for the picture as it is drawn. The picture shows the camera of two frames before (measured on all stages: the global scrolls are a
// function of the camera's place two frames back), so with the camera of now the whole stage jerked near its ends whenever the camera moved: taken
// from the frame's own objects instead (native::Video::camera)
int PictureShift() {
    Machine *m = TheMachine();
    if (!WideNow() || !FeatureOn("widescreen_walls") || !m || m->StageBoard() || m->board.native.camera.stage < 0) {
        return 0;
    }
    const int camera = m->board.native.camera.x, left = Word(sfiii3::kCameraLeft[0]), right = Word(sfiii3::kCameraRight[0]);
    // (zoomed in, as in some super arts, less is seen past the board's own picture, so the camera is held later: half of what is seen, less half the board's)
    const int seen = std::max(0, static_cast<int>(std::min<uint32_t>(m->board.native.registers.screen[7] & 0xFF, 0x80)) * (Video::kWidth / 2 + kMargin) / 0x40 - Video::kWidth / 2);
    return right - left <= 2 * seen ? 0 : std::clamp(camera, left + seen, right - seen) - camera;
}

// solo: and each of the stage's layers by its own speed. One shift for all had the far layers slide along with the fighters near a stage's
// end, while the floor stood still. A layer's place is floor((camera - 512) * speed / 32) from its middle: the speeds, in 32nds of the floor's, of
// global scrolls 1, 3, 6 and 7 by stage, measured 2026-12-30 over 13,000 frames of each with no frame off (2 is the floor's own, 32; 0: not used)
constexpr uint8_t kLayerSpeeds[21][4] = {
    {28, 0, 0, 0},   {24, 22, 0, 0},  {26, 16, 28, 0}, {24, 0, 0, 0},   {20, 0, 0, 0},   {16, 28, 0, 0},  {30, 33, 0, 0},
    {16, 28, 0, 0},  {2, 24, 22, 14}, {16, 24, 36, 18}, {32, 0, 0, 0},  {24, 22, 0, 0},  {16, 24, 36, 18}, {24, 28, 0, 0},
    {24, 20, 0, 0},  {24, 20, 0, 0},  {16, 30, 0, 0},  {24, 36, 0, 0},  {20, 0, 0, 0},   {24, 28, 0, 0},  {30, 26, 0, 0},
};
void LayersNow(native::Video &v, const uint8_t *spriteRam, int shift) {
    std::fill(std::begin(v.over), std::end(v.over), int16_t{0});
    v.byLine = false;
    const int stage = v.camera.stage;
    if (!shift || stage < 0 || stage >= 21) {
        return;
    }
    const auto over = [&](int speed) {
        const auto place = [&](int camera) { return ((camera - 512) * speed) >> 5; };
        return static_cast<int16_t>(shift - (place(v.camera.x + shift) - place(v.camera.x)));
    };
    static constexpr int kScrolls[4] = {1, 3, 6, 7};
    for (int i = 0; i < 4; i++) {
        v.over[kScrolls[i]] = kLayerSpeeds[stage][i] ? over(kLayerSpeeds[stage][i]) : int16_t{0};
    }
    // (0, 4 and 5 are the screen's own, never the stage's: the round's words, the life bars' things)
    v.over[0] = v.over[4] = v.over[5] = static_cast<int16_t>(shift);
    if (stage == 7) { // (its back scrolls line by line: each line of the map by (764 - 2 x line) / 1024 less than its layer, none past line 382; written with the camera of now)
        const uint32_t base = static_cast<uint32_t>((v.registers.tilemap[0][4] >> 8) & 0x7F) << 10;
        const int held = v.camera.x + shift;
        v.byLine = (v.registers.tilemap[0][3] & 0x4000) != 0;
        for (int line = 0; line < 1024; line++) {
            const uint8_t *at = spriteRam + (base | static_cast<uint32_t>((line + 16) & 0x3FF)) * 4;
            const int is = ((at[0] << 8 | at[1]) & 0x3FF) - 512, row = (line & 0x1FF) >= 0x1E0 ? (line & 0x1FF) - 0x200 : line & 0x1FF;
            const int made = -static_cast<int>(std::lround((held - 512) * std::max(0.0, 764 - 1.995 * row) / 1024));
            v.lines[static_cast<size_t>(line)] = static_cast<int16_t>(v.over[1] - (made - is));
        }
    }
}

// The picture's columns, as the window is shaped for it (Game::widestPicture, as the CPS-2 ports have it): at start-up,
// and again whenever widescreen is switched (in the menu). Until 2026-11-08 the game gave none, so the window was made
// 4:3 at start-up and kept so: a widescreen picture shown in it letterboxed (the play-test: "when switching to
// widescreen in the in game menu it shrinks the display and doesnt fill the full wide area")
int WidestPicture() {
    return Video::kWidth + (FeatureOn("widescreen") ? 2 * kMargin : 0);
}

void WidescreenBeforeFrame(Machine &m, bool fighting) {
    const bool on = WideNow();
    static const bool shown = getenv("SOLO_STAGE3D") != nullptr; // (the checks)
    native::g_scene.off = !g_solo.touring && !shown; // (solo: the 3D stages are World Tour's alone)
    m.SetWideMargin(on ? kMargin : 0);
    m.worldShiftNow = PictureShift;
    m.worldLayersNow = LayersNow;
    // (invisible walls: the limits as the game sets them; with another game's stage, which follows the narrowed limits,
    // not offered)
    const bool walls = FeatureOn("widescreen_walls") && !m.StageBoard();
    if (walls && fighting && g.setLeft && Word(sfiii3::kCameraLeft[0]) == g.setLeft && Word(sfiii3::kCameraRight[0]) == g.setRight) {
        // (switched on in a fight: the game's own limits back)
        for (const uint32_t at : sfiii3::kCameraLeft) {
            SetWord(at, g.left);
        }
        for (const uint32_t at : sfiii3::kCameraRight) {
            SetWord(at, g.right);
        }
    }
    if (!on || !fighting || walls) {
        g = {};
        return;
    }
    // (the game sets its limits at a stage's start, and may again: what is not what was made of them is the game's)
    const int16_t left = Word(sfiii3::kCameraLeft[0]), right = Word(sfiii3::kCameraRight[0]);
    if (left != g.setLeft || right != g.setRight) {
        g.left = left;
        g.right = right;
    }
    if (g.right - g.left <= 2 * kMargin) {
        return; // (a stage too narrow to narrow)
    }
    g.setLeft = static_cast<int16_t>(g.left + kMargin);
    g.setRight = static_cast<int16_t>(g.right - kMargin);
    for (const uint32_t at : sfiii3::kCameraLeft) {
        SetWord(at, g.setLeft);
    }
    for (const uint32_t at : sfiii3::kCameraRight) {
        SetWord(at, g.setRight);
    }
}

// The stage's objects in widescreen (the play-test of 2026-11-07: "stage elements that would be offscreen on 4:3 pop in at
// the edges of 16:9"). The stages' things (the effects' records: crates, signs, sawhorses, people) are drawn through the
// game's display entries (disp_pos_trans_entry_r and its kin, 0x060B65E0-0x060B6B00, as the PlayStation 2 version's
// decompilation names them), which push an object for drawing only while range_x_check (0x060B6404) says its place is
// within 193 columns of its layer's middle (the layer's place, or its scripted place in a scripted move): the board's 384
// and a column. So in the wider picture each came on whole, 64 columns inside its edge. With widescreen on, for those
// entries only, the range is wider by the margin and a half-margin more (a thing's place is its middle: one up to that far
// past the picture's edge slides in from outside it). What else asks range_x_check, and range_x_check3 (0x060B64FC:
// projectiles, the characters' things), is left as it is: those decide play, not only what is drawn. Off, the game's own
// routine runs. New Generation's and 2nd Impact's own range_x_check (0x060796CA, 0x0609FABC) keep things within 272
// columns already: wide enough. (games/sfiii3/checkpopin.sh)
namespace {
    constexpr uint32_t kStageHead = 0x02026BAC; // (bg_w: stage_camera.cpp)
    constexpr uint32_t kEntriesFrom = sfiii3::program::kEntriesFrom, kEntriesTo = sfiii3::program::kEntriesTo;
    bool RangeAcross(Guest &g) {
        const uint32_t from = g.PR();
        static const bool log = getenv("SFIII3_WIDE_LOG") != nullptr; // (debugging aid: every ask, its caller and places)
        if (log) {
            const uint32_t w = g.R(4);
            const int fam = static_cast<int16_t>(g.Read16(w + 0x26E));
            fprintf(stderr, "range: from %08X work %08X family %d place %d middle %d\n", from, w, fam, static_cast<int16_t>(g.Read16(w + 0x64)),
                    static_cast<int16_t>(g.Read16(kStageHead + 0x54 + static_cast<uint32_t>((fam - 1) * 0x90) + 0x20)));
        }
        if (!WideNow() || from < kEntriesFrom || from >= kEntriesTo) {
            return false; // (the game's own)
        }
        const uint32_t work = g.R(4);
        const bool chase = (g.Read8(kStageHead + 0x25) & 0x0F) != 0;
        const int family = static_cast<int16_t>(g.Read16(work + 0x26E));
        const uint32_t layer = kStageHead + 0x54 + static_cast<uint32_t>((family - 1) * 0x90);
        const int middle = static_cast<int16_t>(g.Read16(layer + (chase ? 0x58 : 0x20)));
        const int place = static_cast<int16_t>(g.Read16(work + 0x64));
        const int reach = 193 + kMargin + kMargin / 2;
        const int left = static_cast<int16_t>(middle - reach), right = static_cast<int16_t>(middle + reach);
        g.R(0) = place >= left && place <= right ? 1 : 0;
        g.Return(30);
        return true;
    }
    const Lift kWideLifts[] = {
        {"WideRangeAcross", sfiii3::program::kRangeAcross.address, sfiii3::program::kRangeAcross.size, sfiii3::program::kRangeAcross.hash, RangeAcross, false, 0, nullptr, false, Lift::kFirstBoard | Lift::kStageBoards},
    };
} // namespace

void RegisterWidescreen() {
    RegisterLifts(kWideLifts, std::size(kWideLifts));
}

void WidescreenState(Archive &ar) {
    ar.Pod(g);
}

} // namespace cps3recomp
