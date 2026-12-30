// SPDX-License-Identifier: GPL-3.0-only
//
// solo: which layer each thing on the picture is on. The game keeps what it draws in 128 layers, a chain of entries each,
// and gives the video chip one long list of them, front layer last; the chip is not told the layers. Our screens
// (solo_screens.cpp) know the pieces of the game's by their layer, so it is read here from the chains as the game is
// about to hand its list over. Only reads: nothing of the game is changed.
#include "game.h"
#include "lift.h"
#include "machine.h"
#include "program.h"
#include "raster.h"
#include "sfiii3.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace cps3recomp {

namespace {
    constexpr uint32_t kListAsked = 0x020700A9; // byte: the game has a new list to hand over
    constexpr uint32_t kSetShown = 0x020700A8;  // byte: which of the two sets of layers it is
    constexpr uint32_t kSets[2] = {0x0206FE94, 0x0206FC94};
    constexpr int kLayers = 128;
    constexpr uint32_t kNext = 12, kInUse = 18; // (an entry's: where the next is; a byte, 0 past the last)
    constexpr uint32_t kQuakeX = 0x02026BD6, kQuakeY = 0x02026BD8; // words: the frames left of the stage's shake (stages.cpp)
    constexpr uint8_t kMatchOver = 9;
    constexpr uint32_t kMatchStep = 0x020154A9; // (solo_screens.cpp)
    constexpr size_t kMost = 0x1FF;             // (the chip's list holds no more)

    void LayersRead(Guest &g) {
        if (!g.Read8(kListAsked)) {
            return;
        }
        std::vector<uint8_t> layers{native::kNoPriority}; // (the list's first is an empty one)
        const uint32_t set = kSets[g.Read8(kSetShown) != 0];
        for (int layer = kLayers - 1; layer >= 0; layer--) {
            for (uint32_t entry = g.Read32(set + 4 * static_cast<uint32_t>(layer)); entry && g.Read8(entry + kInUse) && layers.size() < kMost;
                 entry = g.Read32(entry + kNext)) {
                layers.push_back(static_cast<uint8_t>(layer));
            }
        }
        g.Board().SetListLayers(std::move(layers));
        // (and where the fight's camera is, for a 3D stage: the stage shows from the black after versus to the black before the
        // winner's screen, solo_screens.cpp)
        const uint8_t state = g.Read8(sfiii3::kMatchState);
        const bool shows = state && !(state >= kMatchOver && g.Read8(kMatchStep));
        const auto word = [&](uint32_t at) { return static_cast<int>(static_cast<int16_t>(g.Read8(at) << 8 | g.Read8(at + 1))); };
        // (some super arts have the camera of their own, bg_w's chase: the normal one stays where it was; measured 2026-12-30)
        const bool chase = (g.Read8(0x02026BD1) & 15) != 0;
        g.Board().SetListCamera({word(chase ? sfiii3::kCameraX + 0x38 : sfiii3::kCameraX), word(chase ? sfiii3::kCameraX + 0x3C : sfiii3::kCameraY), shows ? g.Read8(sfiii3::kStage) : -1, word(kQuakeX), word(kQuakeY)});
    }
    void NoLayers(Guest &g) { // (a cleared screen's list: empty ones only)
        g.Board().SetListLayers({});
        g.Board().SetListCamera({});
    }
} // namespace

// solo, a test: SOLO_STAGE3D=FILE[:STAGE] shows that scene in place of the game's own stage (that one, or all)
void RegisterScene() {
    const char *asked = getenv("SOLO_STAGE3D");
    std::string file = asked ? asked : "";
    if (file.empty()) { // (or stage3d.s3d where the game is started, for the copy the user plays: tools/stage3d/play.py)
        if (FILE *there = fopen("stage3d.s3d", "rb")) {
            fclose(there);
            file = "stage3d.s3d";
            native::g_scene.stage = 1; // (the subway: Alex's stage, in place of the game's own)
        }
    }
    if (file.empty() && !g_solo.portraits.empty()) { // (or beside the settings, where it was made from the player's own game: port/solo_parts.cpp)
        const std::filesystem::path made = std::filesystem::u8path(g_solo.portraits).parent_path() / "stage3d.s3d";
        if (std::error_code none; std::filesystem::exists(made, none)) {
            const std::u8string at = made.u8string();
            file.assign(at.begin(), at.end());
            native::g_scene.stage = 1;
        }
    }
    if (file.empty()) {
        return;
    }
    const size_t at = file.rfind(':');
    if (at != std::string::npos && at > 1 && at + 1 < file.size() && file.find_first_not_of("0123456789", at + 1) == std::string::npos) {
        native::g_scene.stage = atoi(file.c_str() + at + 1);
        file.resize(at);
    }
    native::g_scene.file = file;
    native::g_scene.entrance = [] { return Ram8(sfiii3::kMatchState) == 1; };
    // (a scene of the kind S3D2 is the game's own picture stood up, tools/stage3d/relief.py: what the game puts before that picture
    // as objects, a ladder, a fence, things to break, stays the game's. What it puts behind the picture, a passing train, has a
    // later place than the picture's own, 84; measured on the subway, 2026-12-27)
    // (at its end it may say which of the game's own things before its stage are not to be drawn, a ladder say: their tiles, from
    // and to, how many of those, "GONE": live.py. They are only things to look at: nothing in the fight touches them)
    char kind[4] = {}, last[8] = {};
    static std::vector<std::array<uint32_t, 2>> gone;
    if (FILE *there = fopen(file.c_str(), "rb")) {
        if (fread(kind, 4, 1, there) != 1) {
            kind[3] = 0;
        }
        uint32_t many = 0;
        if (!fseek(there, -8, SEEK_END) && fread(last, 8, 1, there) == 1 && !memcmp(last + 4, "GONE", 4)) {
            memcpy(&many, last, 4);
            gone.resize(std::min<uint32_t>(many, 64));
            if (fseek(there, -8 - static_cast<long>(gone.size() * 8), SEEK_END) || (!gone.empty() && fread(gone.data(), gone.size() * 8, 1, there) != 1)) {
                gone.clear();
            }
        }
        fclose(there);
    }
    if (kind[3] == '3') { // (S3D3, tools/stage3d/live.py: what was behind the picture is in the scene itself, so that it can move)
        native::g_scene.own = [](const native::Object &o) {
            const uint32_t palette = o.words[0] & 0x1FF;
            const uint32_t tile = o.words[0] >> 17;
            return (o.words[2] & 3) == 0 || palette == 0x1FF ||
                   (palette >= 0x80 && palette < 0x100 && (o.priority >= 84 || std::any_of(gone.begin(), gone.end(), [&](const auto &g) { return tile >= g[0] && tile <= g[1]; })));
        };
        return;
    }
    if (kind[3] == '2') {
        native::g_scene.own = [](const native::Object &o) {
            const uint32_t palette = o.words[0] & 0x1FF;
            return (o.words[2] & 3) == 0 || palette == 0x1FF;
        };
        native::g_scene.behind = [](const native::Object &o) {
            const uint32_t palette = o.words[0] & 0x1FF;
            return o.priority >= 84 && palette >= 0x80 && palette < 0x100;
        };
        return;
    }
    // (the same rule as stages.cpp's OwnStageWords: its tilemaps, and the objects of its palettes)
    native::g_scene.own = [](const native::Object &o) {
        const uint32_t palette = o.words[0] & 0x1FF;
        return (o.words[2] & 3) == 0 || (palette >= 0x80 && palette < 0x100) || palette == 0x1FF;
    };
}

void RegisterLayers() {
    RegisterScene();
    constexpr auto &lists = sfiii3::program::kVideoListHeads, &empty = sfiii3::program::kVideoEmptyFrame;
    AddHook("SoloLayers", lists.address, lists.size, lists.hash, LayersRead);
    AddHook("SoloNoLayers", empty.address, empty.size, empty.hash, NoLayers);
}

} // namespace cps3recomp
