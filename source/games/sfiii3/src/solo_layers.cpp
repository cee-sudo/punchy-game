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

#include <vector>

namespace cps3recomp {

namespace {
    constexpr uint32_t kListAsked = 0x020700A9; // byte: the game has a new list to hand over
    constexpr uint32_t kSetShown = 0x020700A8;  // byte: which of the two sets of layers it is
    constexpr uint32_t kSets[2] = {0x0206FE94, 0x0206FC94};
    constexpr int kLayers = 128;
    constexpr uint32_t kNext = 12, kInUse = 18; // (an entry's: where the next is; a byte, 0 past the last)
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
    }
    void NoLayers(Guest &g) { // (a cleared screen's list: empty ones only)
        g.Board().SetListLayers({});
    }
} // namespace

void RegisterLayers() {
    constexpr auto &lists = sfiii3::program::kVideoListHeads, &empty = sfiii3::program::kVideoEmptyFrame;
    AddHook("SoloLayers", lists.address, lists.size, lists.hash, LayersRead);
    AddHook("SoloNoLayers", empty.address, empty.size, empty.hash, NoLayers);
}

} // namespace cps3recomp
