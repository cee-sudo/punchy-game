// SPDX-License-Identifier: GPL-3.0-only
// solo: the sound mixed for a home's speakers: the sound chip's sixteen voices as the game plays them, set against each other
// anew. Heard only: nothing of the board is changed, and "Arcade" in Options > Sound gives the board's own mix.
//
//   music     each song brought to one loudness (they are up to 14 dB apart on the board, measured 2026-12-25, below), and a
//             little lower while hits and voices are loud over it
//   effects   hits, voices, whooshes: against each other exactly as on the board, all by one amount (they are cues to play by,
//             and the ear trained here has to be right on Fightcade), each at its moment: nothing here delays anything
//   a 3D stage with sounds of its own (port/stage_sound.h), "solo_stage_audio": 0, the music as anywhere, and over it the stage's big things
//             (trains), the music a little lower while they are there; 1, no music: the place alone, all of it
//   together  a limiter, so what adds up to more than the samples hold is turned down for a moment, not cut off flat
#include "game.h"
#include "solo_volume.h"
#include "raster.h"
#include "sfiii3.h"
#include "stage_sound.h"
#include "system.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <tuple>
#include <vector>

namespace cps3recomp {
bool MusicVoice(int voice); // music.cpp
int SongNow();
bool SelectSilent(); // solo_screens.cpp

namespace {
constexpr double kRate = native::Mixer::kRate;
// How loud each song is on the board, by ear (LUFS, ITU-R BS.1770: the first 25 seconds, tools' SOLO_SOUNDS), from song 1
constexpr double kLoudness[] = {
    -15.4, -14.5, -13.6, -19.5, -9.9,  -16.1, -19.5, -16.3, -11.8, -14.7, -15.7, -15.5, -14.5, -14.0, -17.0, -16.1, -18.2,
    -15.3, -15.3, -17.6, -18.1, -16.6, -16.9, -13.3, -13.4, -17.6, -18.4, -19.3, -15.9, -18.7, -18.3, -17.6, -17.1, -16.8,
    -17.1, -15.9, -15.5, -14.8, -14.7, -20.3, -18.1, -17.2, -15.3, -24.5, -17.8, -17.8, -17.5, -24.2, -18.7};
constexpr double kMusicLoudness = -19;        // what each is brought to
constexpr double kEffects = 0.85;             // the effects, all alike
constexpr double kUnder = 0.30, kLoudAt = 0.20; // the music so much lower under effects as loud as this
constexpr double kSoft = -30, kLoud = -18, kYield = 0.37; // the music lower under a stage's big things: from the first (dB) on, by the second so much (-4 dB)
constexpr double kMost = 0.94;                // the limiter: nothing over it

// A level that follows another: at once up, slowly down (or as given), by how much of the way it goes each sample
double Way(double seconds) {
    return 1 - std::exp(-1 / (seconds * kRate));
}
constexpr size_t kKept = 2 * 18000; // (samples: under half a second)
struct {
    double open = 1;       // (character select: shut)
    double voice[16] = {}; // how much of each voice is the effects' (0-1), gliding: a voice goes from music to effect and back
    double song = 1, level = 0, under = 0, limit = 1;
    double stage = 0, big = 0; // (a 3D stage heard alone: the music is off there, 1; and how much a big thing is there with the music on; both gliding)
    // (a song that ends at once, as they do on the board between screens, rings out: its last moment again, backwards and dying away)
    std::vector<float> last = std::vector<float>(kKept), rest;
    size_t next = 0, restAt = 0;
    int playing = 0;
} g_mix;

// What the things of the 3D stage sound like, if there is one and they do: beside its file, .snd for .s3d
port::StageSound &StageSounds() {
    static port::StageSound sounds;
    static bool asked = false;
    if (!asked) {
        asked = true;
        std::string file = native::g_scene.file, error;
        if (const size_t dot = file.rfind('.'); dot != std::string::npos) {
            file.replace(dot, std::string::npos, ".snd");
            if (FILE *there = fopen(file.c_str(), "rb")) {
                fclose(there);
                if (!sounds.Load(file, kRate, error)) {
                    fprintf(stderr, "%s\n", error.c_str());
                }
            }
        }
    }
    return sounds;
}

double SongGain(int song) {
    static double last = 1;
    if (song >= 1 && song <= static_cast<int>(std::size(kLoudness))) {
        last = std::pow(10, std::clamp(kMusicLoudness - kLoudness[song - 1], -10.0, 5.0) / 20);
    }
    return last * (10 - cps3recomp::MusicDown()) / 10.0; // (Options' MUSIC VOLUME)
}
} // namespace

// How much louder or softer than on the board a song is to be, for one loudness for all
double SoloSongGain(int song) {
    return SongGain(song);
}

// The frame just mixed voice by voice, into `out`
void SoloMix(Machine &m, std::vector<int16_t> &out) {
    static const double kVoice = Way(0.002), kSong = Way(0.03), kUp = Way(0.004), kDown = Way(0.12), kDip = Way(0.02), kBack = Way(0.35), kLetGo = Way(0.10);
    static const double kSink = Way(0.25), kRise = Way(0.8);
    const native::Mixer &mixer = m.board.nativeSound;
    const size_t frames = mixer.Mix().size() / 2;
    const double song = SongGain(SongNow()), effects = kEffects * (10 - FeatureValue("solo_effects")) / 10.0, open = SelectSilent() ? 0 : 1;
    if (const int now = SongNow(); now != g_mix.playing) {
        g_mix.playing = now;
        g_mix.rest.clear();
        g_mix.restAt = 0;
        const size_t kept = std::min(g_mix.next, kKept) / 2;
        for (size_t i = 0; i < kept; i++) {
            const float left = 1 - static_cast<float>(i) / static_cast<float>(kept);
            for (size_t side = 0; side < 2; side++) {
                g_mix.rest.push_back(g_mix.last[(g_mix.next - 2 * (i + 1) + side) % kKept] * left * left);
            }
        }
        g_mix.next = 0;
    }
    // (the stage's own sounds, all of them, first by themselves)
    static std::vector<double> place;
    port::StageSound &sounds = StageSounds();
    uint32_t time = 0;
    int since = -1;
    double camera = 0;
    const bool alone = FeatureValue("solo_stage_audio") == 1, there = sounds.Loaded() && m.SceneHeard(time, camera, since);
    if (sounds.Loaded()) {
        place.assign(frames * 2, 0);
        sounds.Mix(place.data(), frames, there, time, camera, since, !alone);
    }
    double big = 0;
    if (there && !alone) {
        for (const double v : place) {
            big += v * v;
        }
        big = std::clamp((10 * std::log10(big / static_cast<double>(place.size()) + 1e-12) - kSoft) / (kLoud - kSoft), 0.0, 1.0);
    }
    double to[16];
    for (int v = 0; v < 16; v++) {
        to[v] = MusicVoice(v) ? 0 : 1;
    }
    for (size_t i = 0; i < frames; i++) {
        double music[2] = {}, hits[2] = {};
        for (int v = 0; v < 16; v++) {
            double &part = g_mix.voice[v];
            part += (to[v] - part) * kVoice;
            const std::vector<int32_t> &mix = mixer.VoiceMix(v);
            if (mix.size() < (i + 1) * 2) {
                continue;
            }
            for (int side = 0; side < 2; side++) {
                const double s = mix[i * 2 + side] / 32768.0;
                hits[side] += s * part;
                music[side] += s * (1 - part);
            }
        }
        const double now = std::max(std::fabs(hits[0]), std::fabs(hits[1]));
        g_mix.level += (now - g_mix.level) * (now > g_mix.level ? kUp : kDown);
        const double under = std::min(g_mix.level / kLoudAt, 1.0) * kUnder;
        g_mix.under += (under - g_mix.under) * (under > g_mix.under ? kDip : kBack);
        g_mix.song += (song - g_mix.song) * kSong;
        g_mix.stage += ((there && alone ? 1.0 : 0.0) - g_mix.stage) * kSong;
        g_mix.big += (big - g_mix.big) * (big > g_mix.big ? kSink : kRise);
        double heard[2];
        for (int side = 0; side < 2; side++) {
            double song = music[side] * g_mix.song * (1 - g_mix.stage) * (1 - kYield * g_mix.big);
            g_mix.last[g_mix.next++ % kKept] = static_cast<float>(song);
            if (g_mix.restAt < g_mix.rest.size()) {
                song += g_mix.rest[g_mix.restAt++];
            }
            heard[side] = song * (1 - g_mix.under) + hits[side] * effects;
            if (!place.empty()) { // (under hits and voices a little lower, as the music: they are cues to play by)
                heard[side] += place[i * 2 + static_cast<size_t>(side)] * (1 - 1.2 * g_mix.under);
            }
        }
        const double most = std::max(std::fabs(heard[0]), std::fabs(heard[1]));
        const double limit = most > kMost ? kMost / most : 1;
        g_mix.limit = limit < g_mix.limit ? limit : g_mix.limit + (1 - g_mix.limit) * kLetGo;
        g_mix.limit = std::min(g_mix.limit, limit);
        g_mix.open += (open - g_mix.open) * kSong;
        for (const double s : heard) {
            out.push_back(static_cast<int16_t>(std::lround(std::clamp(s * g_mix.open * g_mix.limit, -1.0, 1.0) * 32767)));
        }
    }
}

void RegisterSoloMix(Game &game) {
    game.features.push_back({"solo_stage_audio", "Sound", "Audio mode", "On a 3D stage: the game's music with the stage's big sounds over it, or the stage's sounds alone.", 0, {"Music", "Soundscape"}});
    g_solo.mix = SoloMix;
    g_solo.selectSilent = SelectSilent;
    StageSounds(); // (read at the start, not in a fight; solo_layers.cpp has the file by now)
}

} // namespace cps3recomp
