// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the Third Strike: Solo Edition contributors
#pragma once
#include "game.h"

// Options' MUSIC VOLUME. A setting's default is always its choice 0, and this one's is 80% (the user, 2026-12-28): so its choices begin
// there, go down to Off, and end with 100% and 90%. In tenths taken off, 0 (100%) to 10 (off)
namespace cps3recomp {
inline constexpr const char *kMusicVolume = "solo_music_level"; // (solo_music_volume, before: there 0 was 100%)
inline int MusicDown() {
    return (FeatureSetting(kMusicVolume) + 2) % 11;
}
inline void SetMusicDown(int down) {
    SetFeatureValue(kMusicVolume, (down + 9) % 11);
}
} // namespace cps3recomp
